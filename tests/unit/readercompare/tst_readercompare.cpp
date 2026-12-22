#include "sessionqueue.h"
#include "core/database.h"
#include "core/bookfinder.h"
#include "core/downloads.h"
#include "core/readerdevice.h"
#include "core/readerpayload.h"
#include "core/session.h"
#include "core/progresssync.h"
#include "core/epubmailbox.h"
#include "fakeinkview.h"
#include "fakeserver.h"
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

static const QString prefix = "pbr:/webkit?##";

class TestReaderCompare : public QObject
{
    Q_OBJECT
    FakeInkview ink;

private slots:
    void inkPadTemporaryDirectory()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QDir fs(root.path());
        QVERIFY(fs.mkpath("var/tmp"));
        QVERIFY(QFile::link(fs.filePath("var/tmp"), fs.filePath("tmp")));
        QTemporaryDir box(fs.filePath("tmp/pbo-epub-XXXXXX"));
        QVERIFY(box.isValid());
        const auto name = QFileInfo(box.path()).fileName();
        const auto real = fs.filePath("var/tmp/") + name;
        const auto alias = fs.filePath("tmp/") + name;
        QCOMPARE(epubMailbox(alias, fs.filePath("tmp")), real);
        QCOMPARE(epubMailbox(real, fs.filePath("var/tmp")), real);
        QVERIFY(epubMailbox(real, fs.filePath("tmp")).isEmpty());
        QVERIFY(epubMailbox(fs.filePath("tmp/../tmp/") + name, fs.filePath("tmp")).isEmpty());
        const auto link = fs.filePath("tmp/pbo-epub-000000");
        QVERIFY(QFile::link(real, link));
        QVERIFY(epubMailbox(link, fs.filePath("tmp")).isEmpty());
        QVERIFY(QFile::setPermissions(real, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadOther));
        QVERIFY(epubMailbox(alias, fs.filePath("tmp")).isEmpty());
    }

    void epubBackgroundHandover()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Database db(dir.filePath("local.db"));
        db.setText("serverUrl", "https://example.invalid");
        db.setText("username", "tester");
        db.setText("refreshToken", "dummy");
        Session session(&db);
        const auto owner = session.downloadAccount();
        QVERIFY(!owner.isEmpty());
        const auto file = QFINDTESTDATA("../readerbook/sample.epub");
        db.saveBook(2, {{"title", "Test"}});
        db.addBookFile(2, file);
        db.recordEpubSource(file, owner, 11);
        ProgressSync sync(nullptr, &session, &db, [owner] { return owner; });
        readerdevice::Snapshot row{"default", "epubcfi(/6/2!/4/2/3:0)", true, true, 0};
        row.utcMs = 1797700000000;
        row.awakeMs = 10000;
        QString selected;
        sync.read = [&](const QString &path) { selected = path; return row; };
        sync.startBackground(file);
        QVERIFY(!sync.enabled);
        db.setFlag("reading-progress/" + owner, true);
        db.setFlag("reading-sessions/" + owner, true);
        sync.startBackground(dir.filePath("other.epub"));
        QVERIFY(sync.enabled);
        QVERIFY(selected.isEmpty());
        qputenv("PBOOKORBIT_OFFLINE", "1");
        sync.startBackground(file);
        row.utcMs += 12000;
        row.awakeMs += 12000;
        sync.sampleForTest();
        sync.handOver();
        sync.handOver();
        qunsetenv("PBOOKORBIT_OFFLINE");
        QCOMPARE(selected, file);
        const auto pending = db.pendingSessions(owner);
        QCOMPARE(pending.size(), 1);
        QCOMPARE(pending.first().toMap().value("payload").toMap().value("durationSeconds").toInt(), 12);
    }

    void delayedNativePosition_data()
    {
        QTest::addColumn<bool>("multiple");
        QTest::newRow("one interval") << false;
        QTest::newRow("two intervals one save") << true;
    }

    void delayedNativePosition()
    {
        QFETCH(bool, multiple);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Database db(dir.filePath("local.db"));
        db.setText("serverUrl", "https://example.invalid");
        db.setText("username", "tester");
        db.setText("refreshToken", "dummy");
        Session session(&db);
        const auto owner = session.downloadAccount();
        const auto file = QFINDTESTDATA("../readerbook/sample.epub");
        db.saveBook(2, {{"title", "Test"}});
        db.addBookFile(2, file);
        db.recordEpubSource(file, owner, 11);
        db.setFlag("reading-progress/" + owner, true);
        db.setFlag("reading-sessions/" + owner, true);
        ProgressSync sync(nullptr, &session, &db, [owner] { return owner; });
        readerdevice::Snapshot row{"default", "epubcfi(/6/2!/4/2/3:0)", true, true, 0};
        row.utcMs = 1797700000000;
        row.awakeMs = 10000;
        sync.read = [&](const QString &) { return row; };
        const auto sample = [&](int elapsed, int awake) {
            row.utcMs += elapsed;
            row.awakeMs += awake;
            row.suspendMs += elapsed - awake;
            sync.sampleForTest();
        };
        const auto pending = [&](int i) {
            return db.pendingSessions(owner).value(i).toMap().value("payload").toMap();
        };
        qputenv("PBOOKORBIT_OFFLINE", "1");
        sync.startBackground(file);
        for (int i = 0; i < 75; ++i)
            sample(3000, 3000);
        const auto end = row.utcMs;
        sample(64000, 1000);
        const auto initial = pending(0);
        sync.retrySessions();
        if (multiple) {
            sample(12000, 12000);
            sample(63000, 1000);
        }
        row.active = false;
        sample(180000, 1000);
        const auto unchanged = pending(multiple ? 1 : 0);
        row.profile = "other";
        row.position = "epubcfi(/6/4!/4/2/1:3)";
        sample(3000, 3000);
        const auto foreign = pending(multiple ? 1 : 0);
        row.profile = "default";
        row.position = "epubcfi(/6/4!/4/2/2)";
        sample(3000, 3000);
        const auto invalid = pending(multiple ? 1 : 0);
        row.position = "epubcfi(/6/4!/4/2/1:3)";
        sample(3000, 3000);
        const auto final = pending(multiple ? 1 : 0);
        row.position = "epubcfi(/6/4!/4/2/1:5)";
        sample(3000, 3000);
        qunsetenv("PBOOKORBIT_OFFLINE");
        QCOMPARE(initial.value("durationSeconds").toInt(), 225);
        QCOMPARE(initial.value("endMs").toLongLong(), end);
        QVERIFY(initial.value("awaitPosition").toBool());
        QVERIFY(unchanged.value("awaitPosition").toBool());
        QCOMPARE(foreign, unchanged);
        QCOMPARE(invalid, unchanged);
        if (multiple) {
            QVERIFY(db.pendingSessions(owner).isEmpty());
            QCOMPARE(sync.sessionCount, 0);
            QCOMPARE(sync.sessionStatus, "no-progress");
            return;
        }
        QCOMPARE(final.value("endPosition").toString(), QString("epubcfi(/6/4!/4/2/1:3)"));
        QCOMPARE(final.value("sessionId"), unchanged.value("sessionId"));
        QCOMPARE(final.value("endMs"), unchanged.value("endMs"));
        QVERIFY(!final.contains("awaitPosition"));
        QCOMPARE(pending(multiple ? 1 : 0), final);
        QVERIFY(!final.contains("unknownStart"));
        QVERIFY(!final.contains("timeOnly"));
        QCOMPARE(db.pendingSessions(owner).size(), 1);
        const auto id = final.value("sessionId").toString();
        QVERIFY(!db.updatePendingSession("other", id, final));
        QVERIFY(!db.updatePendingSession(owner, "wrong", final));
    }

    void offlineBooksKeepSeparateTargets()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Database db(dir.filePath("session.db"));
        FakeServer server;
        const QString path = QFINDTESTDATA("../readerbook/sample.epub");
        QFile fixture(path);
        QVERIFY(fixture.open(QIODevice::ReadOnly));
        const auto bytes = fixture.readAll();
        const QString a = "epubcfi(/6/2!/4/2/3:0)";
        const QString b = "epubcfi(/6/4!/4/2/1:3)";
        server.respond("POST", "/api/v1/auth/login", 200, "auth/login-success.json");
        server.respond("POST", "/api/v1/auth/refresh", 200, "auth/refresh-success.json");
        server.respond("POST", "/api/v1/auth/logout", 204);
        Session session(&db);
        session.signIn(server.url(), "tester", "dummy");
        QTRY_VERIFY(session.signedIn());
        ink.reset({}, false, {});
        auto sample = [&](const QString &file) {
            return readerdevice::Snapshot{"default", file.contains("first") ? a : b};
        };
        {
            Downloads downloads(&session, &db);
            downloads.setReaderDeviceForTest(sample);
            downloads.setSyncEnabled(true);
            for (int id : {1, 2}) {
                const auto prefix = QString("/api/v1/books/files/%1/").arg(id + 10);
                const QVariantMap file{{"id", id + 10}, {"format", "epub"}, {"role", "primary"},
                                       {"fileHash", bookFileHash(path)}};
                const QVariantMap book{{"id", id}, {"title", "Offline"}, {"files", QVariantList{file}}};
                server.respondBytes(prefix + "download", bytes, id == 1 ? "first.epub" : "second.epub");
                server.respondJson("GET", QString("/api/v1/books/%1").arg(id), 200, book);
                server.respondJson("GET", prefix + "progress", 200,
                                   QVariantMap{{"cfi", id == 1 ? a : b}, {"percentage", 10}});
                downloads.download(book);
                QTRY_COMPARE(downloads.bookId(), -1);
                qputenv("PBOOKORBIT_OFFLINE", "1");
                const bool opened = downloads.open(id);
                qunsetenv("PBOOKORBIT_OFFLINE");
                QVERIFY(opened);
                QCOMPARE(downloads.syncStatus(), "offline");
            }
        }
        Downloads restored(&session, &db);
        restored.setReaderDeviceForTest(sample);
        QTRY_COMPARE(restored.syncStatus(), QString("same"));
        const auto firstFile = db.bookFiles(1).first();
        QTRY_COMPARE(db.readerCheck(firstFile, "reading-progress", "default").value("base").toString(), a);
        QCOMPARE(restored.syncLocal(), b);
        QCOMPARE(restored.syncBooks().size(), 2);
        restored.scanForTest({{firstFile, "externally opened"}});
        QTRY_COMPARE(restored.syncLocal(), a);
        QTRY_COMPARE(restored.syncStatus(), QString("same"));
        restored.scanForTest({{firstFile, "externally opened"}, {db.bookFiles(2).first(), "new position"}});
        QTRY_COMPARE(restored.syncLocal(), b);
        QTRY_COMPARE(restored.syncStatus(), QString("same"));
        QCOMPARE(ink.openedBooks().size(), 2);
        // Modifying the download must invalidate even an otherwise valid location.
        QFile changed(db.bookFiles(2).first());
        QVERIFY(changed.open(QIODevice::Append));
        QCOMPARE(changed.write("x"), 1);
        changed.close();
        restored.syncNow();
        QTRY_COMPARE(restored.syncStatus(), QString("unsupported"));
        restored.setSyncEnabled(false);
        session.signOut();
        QTRY_VERIFY(!session.busy());
    }

    void cancelBeforeProgressRetry()
    {
        QTemporaryDir dir;
        Database db(dir.filePath("session.db"));
        FakeServer server;
        server.respond("POST", "/api/v1/auth/login", 200, "auth/login-success.json");
        server.respond("POST", "/api/v1/auth/refresh", 200, "auth/refresh-success.json");
        server.hold("POST", "/api/v1/auth/refresh");
        const QString progress = "/api/v1/books/files/1/progress";
        server.respond("POST", progress, 401);
        Session session(&db);
        session.signIn(server.url(), "tester", "dummy");
        QTRY_VERIFY(session.signedIn());
        bool current = true;
        int result = -1;
        session.guardedRequest("POST", "/books/files/1/progress", QJsonDocument(QJsonObject{}),
                               [&](const QByteArray &) { result = 200; },
                               [&](int code, const QString &) { result = code; }, [&] { return current; });
        QTRY_VERIFY(server.requests().size() >= 3);
        current = false;
        server.release("POST", "/api/v1/auth/refresh");
        QTRY_COMPARE(result, 0);
        int posts = 0;
        for (const auto &request : server.requests())
            posts += request.toMap().value("path") == progress;
        QCOMPARE(posts, 1);
    }

    void existingEpubRequiresIdenticalContent()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Database db(dir.filePath("session.db"));
        FakeServer server;
        const QString path = QFINDTESTDATA("../readerbook/sample.epub");
        QFile fixture(path);
        QVERIFY(fixture.open(QIODevice::ReadOnly));
        const auto bytes = fixture.readAll();
        const auto file = dir.filePath("private-title.epub");
        QVERIFY(QFile::copy(path, file));
        server.respond("POST", "/api/v1/auth/login", 200, "auth/login-success.json");
        server.respond("POST", "/api/v1/auth/refresh", 200, "auth/refresh-success.json");
        server.respond("POST", "/api/v1/auth/logout", 204);
        const QVariantMap source{{"id", 11}, {"fileHash", bookFileHash(path)}};
        server.respondJson("GET", "/api/v1/books/2", 200, QVariantMap{{"files", QVariantList{source}}});
        const QString progress = "/api/v1/books/files/11/progress";
        const QString download = "/api/v1/books/files/11/download";
        server.respondJson("GET", progress, 200, QVariantMap{{"cfi", QVariant()}, {"percentage", 0}});
        Session session(&db);
        Downloads downloads(&session, &db);
        readerdevice::Snapshot snapshot{"private-profile", "epubcfi(/6/2!/4/2/3:0)"};
        downloads.setReaderDeviceForTest([&](const QString &) { return snapshot; });
        session.signIn(server.url(), "tester", "dummy");
        QTRY_VERIFY(session.signedIn());
        downloads.addExisting({{2, file, {{"id", 2}, {"title", "private-title"}}}});
        downloads.setSyncEnabled(true);
        QCOMPARE(downloads.syncBooks().first().toMap().value("status").toString(), "unlinked");
        auto different = bytes;
        different[10] = 'Z';
        server.respondBytes(download, different, "private-title.epub");
        downloads.syncSelect(file);
        QTRY_COMPARE(downloads.syncStatus(), QString("unsupported"));
        QVERIFY(!db.hasEpubSource(file));
        QVERIFY(!downloads.syncReason().isEmpty());
        server.respondBytes(download, bytes, "private-title.epub");
        downloads.syncNow();
        QTRY_COMPARE(downloads.syncStatus(), QString("local"));
        QCOMPARE(downloads.epubFileId(2, file), 11);
        QVERIFY(db.readerCheck(file, "reading-progress", snapshot.profile).isEmpty());
        for (const auto &request : server.requests())
            if (request.toMap().value("path") == progress)
                QCOMPARE(request.toMap().value("method").toString(), "GET");

        snapshot = {};
        snapshot.issue = "handler";
        downloads.syncNow();
        QCOMPARE(downloads.syncStatus(), "unsupported");
        QCOMPARE(downloads.syncReason(), readerdevice::issueMessage("handler"));
        QFile log("./system/mnt/ext1/pbookorbit-sync.log");
        QVERIFY(log.open(QIODevice::ReadOnly));
        const auto data = log.readAll();
        QVERIFY(data.contains("reject=handler"));
        QVERIFY(!data.contains("private-") && !data.contains("epubcfi") && !data.contains("tester"));
        downloads.setSyncLogging(false);
        downloads.syncNow();
        QCOMPARE(log.size(), data.size());
        downloads.setSyncEnabled(false);
        QVERIFY(downloads.syncBooks().isEmpty());
        session.signOut();
        QTRY_VERIFY(!session.busy());
    }

    void durableSessions() { checkSessionQueue(); }

    void sessionPayload()
    {
        const auto file = QFINDTESTDATA("../readerbook/sample.epub");
        const QString a = "epubcfi(/6/2!/4/2/3:0)";
        const QString b = "epubcfi(/6/4!/4/2/1:3)";
        const auto payload = [&](QString from, QString to) {
            return readerPayload(file, {1797700000000, 1797700017000, from, to});
        };
        QVERIFY(payload(a, a).isEmpty());
        QVERIFY(payload(b, a).isEmpty());
        QVERIFY(payload({}, b).isEmpty());
        QVERIFY(payload(a, {}).isEmpty());
        QCOMPARE(payload(a, b).value("progressDelta").toDouble(), 60.0);
        QCOMPARE(payload(a, b).value("endProgress").toDouble(), 80.0);
    }

    void jumpAfterRestart() { checkTime(false, false, true); }
    void noProgressAfterClose() { checkTime(false, true); }
    void readingTimeConsentRestartAndRetry() { checkTime(false); }
    void sessionConflictSurvivesRestart() { checkTime(true); }

private:
    void checkTime(bool conflict, bool unchanged = false, bool jump = false)
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Database db(dir.filePath("session.db"));
        FakeServer server;
        const QString url = "/api/v1/books/files/11/sessions";
        const QString path = QFINDTESTDATA("../readerbook/sample.epub");
        QFile fixture(path);
        QVERIFY(fixture.open(QIODevice::ReadOnly));
        server.respond("POST", "/api/v1/auth/login", 200, "auth/login-success.json");
        server.respond("POST", "/api/v1/auth/refresh", 200, "auth/refresh-success.json");
        server.respond("POST", "/api/v1/auth/logout", 204);
        server.respondBytes("/api/v1/books/files/11/download", fixture.readAll(), "Time.epub");
        const QVariantMap file{{"id", 11}, {"format", "epub"}, {"role", "primary"},
                               {"fileHash", bookFileHash(path)}};
        const QVariantMap book{{"id", 2}, {"title", "Time"}, {"files", QVariantList{file}}};
        server.respondJson("GET", "/api/v1/books/2", 200, book);
        readerdevice::Snapshot row{"profile-a", "epubcfi(/6/2!/4/2/3:0)", true, true, 0};
        row.utcMs = 1797700000000;
        row.awakeMs = 10000;
        const auto device = [&](const QString &) { return row; };
        server.respondJson("GET", "/api/v1/books/files/11/progress", 200,
                           QVariantMap{{"cfi", row.position}, {"percentage", 10}});
        server.respond("POST", url, 503);
        const auto requests = [&] {
            QVariantList bodies;
            for (const auto &item : server.requests()) {
                const auto request = item.toMap();
                if (request.value("path") == url)
                    bodies.append(request.value("body"));
            }
            return bodies;
        };
        Session session(&db);
        session.signIn(server.url(), "tester", "dummy");
        QTRY_VERIFY(session.signedIn());
        const auto account = session.downloadAccount();
        const auto sample = [&](Downloads &downloads, bool active, int ms) {
            row.active = active;
            row.utcMs += ms;
            row.awakeMs += ms;
            downloads.sampleReaderForTest();
        };
        QString id;
        {
            Downloads downloads(&session, &db);
            downloads.setReaderDeviceForTest(device);
            downloads.download(book);
            QTRY_COMPARE(downloads.bookId(), -1);
            downloads.setSyncEnabled(true);
            downloads.scanForTest({{db.bookFiles(2).first(), "open"}});
            QTRY_COMPARE(downloads.syncStatus(), QString("same"));
            sample(downloads, true, 12000);
            sample(downloads, false, 1000);
            QTRY_COMPARE(downloads.syncStatus(), QString("same"));
            QVERIFY(!downloads.syncSessions());
            QVERIFY(db.pendingSessions(account).isEmpty());
            QVERIFY(requests().isEmpty());

            downloads.setSyncSessions(true);
            if (jump) {
                const auto filePath = db.bookFiles(2).first();
                const QString target = "epubcfi(/6/4!/4/2/1:3)";
                auto state = db.readerCheck(filePath, "reading-progress", row.profile);
                state.insert("jumpFrom", row.position);
                state.insert("base", target);
                QVERIFY(db.saveReaderCheck(filePath, "reading-progress", row.profile, state));
                server.respondJson("GET", "/api/v1/books/files/11/progress", 200,
                                   QVariantMap{{"cfi", target}, {"percentage", 80}});
                row.active = true;
            } else {
                sample(downloads, true, 1000);
                sample(downloads, true, 12000);
                if (conflict) {
                    row.position = "epubcfi(/6/4!/4/2/1:3)";
                    row.reader = false;
                    server.respondJson("GET", "/api/v1/books/files/11/progress", 200,
                                       QVariantMap{{"cfi", "epubcfi(/6/4!/4/2/1:5)"}, {"percentage", 80}});
                    sample(downloads, false, 1000);
                    QTRY_COMPARE(downloads.syncStatus(), QString("conflict"));
                    QTRY_COMPARE(downloads.syncSessionStatus(), QString("conflict"));
                    QVERIFY(requests().isEmpty());
                    qputenv("PBOOKORBIT_OFFLINE", "1");
                    downloads.syncNow();
                    qunsetenv("PBOOKORBIT_OFFLINE");
                    QCOMPARE(downloads.syncStatus(), "offline");
                } else {
                    qputenv("PBOOKORBIT_OFFLINE", "1");
                    sample(downloads, false, 1000);
                    qunsetenv("PBOOKORBIT_OFFLINE");
                    QCOMPARE(downloads.syncSessionStatus(), "offline");
                }
                QCOMPARE(downloads.syncSessionCount(), 1);
                id = db.pendingSessions(account).first().toMap().value("payload").toMap().value("sessionId").toString();
                QVERIFY(!id.isEmpty());
            }
        }
        if (unchanged) {
            const QString newer = "epubcfi(/6/4!/4/2/1:3)";
            for (const QString &kind : {"timeOnly", "unknownStart", "same", "backward"}) {
                QVariantMap old{{"sessionId", kind}, {"startMs", row.utcMs - 17000},
                                {"endMs", row.utcMs}, {"durationSeconds", 17},
                                {"startPosition", kind == "backward" ? newer : row.position},
                                {"endPosition", kind == "same" || kind == "backward" ? row.position : newer}};
                if (kind == "timeOnly" || kind == "unknownStart")
                    old.insert(kind, true);
                QVERIFY(db.enqueueSession(account, db.bookFiles(2).first(), row.profile, old));
            }
        }
        Downloads restored(&session, &db);
        restored.setReaderDeviceForTest(device);
        if (jump) {
            QTRY_COMPARE(restored.syncStatus(), QString("same"));
            sample(restored, true, 12000);
            row.position = "epubcfi(/6/4!/4/2/1:3)";
            row.reader = false;
            sample(restored, false, 1000);
            QTRY_COMPARE(restored.syncStatus(), QString("same"));
            sample(restored, false, 10000);
            QTRY_VERIFY(db.pendingSessions(account).isEmpty());
            QCOMPARE(restored.syncSessionStatus(), "no-progress");
            QVERIFY(requests().isEmpty());
            return;
        }
        if (conflict) {
            QTRY_COMPARE(restored.syncSessionStatus(), QString("conflict"));
            restored.syncRetrySessions();
            QTRY_COMPARE(restored.syncSessionStatus(), QString("conflict"));
            QVERIFY(requests().isEmpty());
            server.respond("POST", url, 204);
            server.respondJson("GET", "/api/v1/books/files/11/progress", 200,
                               QVariantMap{{"cfi", row.position}, {"percentage", 80}});
            restored.syncNow();
            QTRY_COMPARE(restored.syncStatus(), QString("same"));
            QTRY_COMPARE(restored.syncSessionStatus(), QString("sent"));
            QCOMPARE(requests().size(), 1);
            QCOMPARE(requests().first().toMap().value("sessionId"), id);
            QCOMPARE(requests().first().toMap().value("durationSeconds").toInt(), 12);
            QVERIFY(db.pendingSessions(account).isEmpty());
            return;
        }
        QTRY_COMPARE(restored.syncSessionStatus(), QString("position"));
        restored.syncRetrySessions();
        QTRY_COMPARE(restored.syncSessionStatus(), QString("position"));
        QVERIFY(requests().isEmpty());
        row.reader = false;
        sample(restored, false, 3000);
        sample(restored, false, 6000);
        QVERIFY(requests().isEmpty());
        QCOMPARE(db.pendingSessions(account).size(), 1);
        if (unchanged) {
            sample(restored, false, 3000); // grace period expired, same page
            QTRY_VERIFY(db.pendingSessions(account).isEmpty());
            QCOMPARE(restored.syncSessionCount(), 0);
            QCOMPARE(restored.syncSessionStatus(), "no-progress");
            restored.syncRetrySessions();
            QTRY_COMPARE(restored.syncStatus(), QString("same"));
            QVERIFY(requests().isEmpty());
            // A new reading interval ending behind its start is discarded.
            row.reader = true;
            sample(restored, true, 1000);
            sample(restored, true, 12000);
            row.position = "epubcfi(/6/2!/4/2/2/1:0)";
            row.reader = false;
            sample(restored, false, 1000);
            QTRY_COMPARE(restored.syncStatus(), QString("server"));
            QCOMPARE(restored.syncSessionStatus(), "no-progress");
            QVERIFY(db.pendingSessions(account).isEmpty());
            QVERIFY(requests().isEmpty());
            return;
        }
        row.position = "epubcfi(/6/4!/4/2/1:3)";
        server.respondJson("GET", "/api/v1/books/files/11/progress", 200,
                           QVariantMap{{"cfi", row.position}, {"percentage", 80}});
        sample(restored, false, 3000);
        QTRY_COMPARE(restored.syncSessionStatus(), QString("error"));
        QVERIFY(restored.syncSessions());
        QCOMPARE(requests().size(), 1);
        const auto body = requests().first().toMap();
        QCOMPARE(body.value("sessionId"), id);
        QCOMPARE(body.value("durationSeconds").toInt(), 12);
        QCOMPARE(body.value("progressDelta").toDouble(), 60.0);
        QCOMPARE(body.value("endProgress").toDouble(), 80.0);
        QVERIFY(!body.contains("startPosition") && !body.contains("profile") && !body.contains("path"));
        server.respond("POST", url, 204);
        row.profile = "profile-b";
        restored.syncRetrySessions();
        QTRY_COMPARE(restored.syncSessionStatus(), QString("unsupported"));
        QCOMPARE(requests().size(), 1);
        // The reader has closed, but a session still needs to be sent.
        row.profile = "profile-a";
        std::function<void(bool)> connected;
        session.connectForTest = [&](auto done) { connected = done; };
        qputenv("PBOOKORBIT_OFFLINE", "1");
        row.suspendMs += 2000;
        sample(restored, false, 3000);
        qunsetenv("PBOOKORBIT_OFFLINE");
        QVERIFY(connected);
        connected(true);
        session.connectForTest = {};
        QTRY_COMPARE(restored.syncSessionStatus(), QString("sent"));
        QCOMPARE(requests().size(), 2);
        QCOMPARE(requests().last().toMap(), body);
        QVERIFY(db.pendingSessions(account).isEmpty());
        row.reader = true;
        sample(restored, true, 1000);
        sample(restored, true, 10000);
        sample(restored, false, 1000);
        QCOMPARE(restored.syncSessionCount(), 1);
        restored.setSyncSessions(false);
        QVERIFY(db.pendingSessions(account).isEmpty());
        QTRY_COMPARE(restored.syncStatus(), QString("same"));
        QCOMPARE(requests().size(), 2);
        restored.setSyncEnabled(false);
        session.signOut();
        QTRY_VERIFY(!session.busy());
    }

private slots:
    void serverElementIds()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Database db(dir.filePath("session.db"));
        FakeServer server;
        const QString url = "/api/v1/books/files/11/progress";
        const QString a = "epubcfi(/6/2!/4/2/1:0)";
        const QString b = "epubcfi(/6/16!/4/2[section-a]/4/4[part-b]/2/1:0)";
        const QString c = "epubcfi(/6/16!/4/2/4/4/2/1:0)";
        const QString path = QFINDTESTDATA("../readerbook/assertions.epub");
        QFile fixture(path);
        QVERIFY(fixture.open(QIODevice::ReadOnly));
        server.respond("POST", "/api/v1/auth/login", 200, "auth/login-success.json");
        server.respond("POST", "/api/v1/auth/refresh", 200, "auth/refresh-success.json");
        server.respond("POST", "/api/v1/auth/logout", 204);
        server.respondBytes("/api/v1/books/files/11/download", fixture.readAll(), "Choices.epub");
        const auto edition = [&](const QString &hash) {
            const QVariantMap source{{"id", 11}, {"fileHash", hash}};
            server.respondJson("GET", "/api/v1/books/2", 200, QVariantMap{{"files", QVariantList{source}}});
        };
        const auto progress = [&](const QString &cfi) {
            server.respondJson("GET", url, 200, QVariantMap{{"cfi", cfi}, {"percentage", 80}});
        };
        edition(bookFileHash(path));
        progress(b);
        Session session(&db);
        readerdevice::Snapshot row{"default", a};
        Downloads downloads(&session, &db);
        downloads.setReaderDeviceForTest([&](const QString &) { return row; });
        session.signIn(server.url(), "tester", "dummy");
        QTRY_VERIFY(session.signedIn());
        ink.reset({}, false, {});
        const QVariantMap file{{"id", 11}, {"format", "epub"}, {"role", "primary"}};
        downloads.download({{"id", 2}, {"title", "Position"}, {"files", QVariantList{file}}});
        QTRY_COMPARE(downloads.bookId(), -1);
        QVERIFY(downloads.open(2));
        QCOMPARE(downloads.syncStatus(), "off");
        downloads.setSyncEnabled(true);
        QCOMPARE(downloads.syncBooks().size(), 1);
        const auto devicePath = db.bookFiles(2).first();
        downloads.syncSelect(devicePath);
        QTRY_COMPARE(downloads.syncStatus(), QString("unbased"));
        QVERIFY(db.readerCheck(devicePath, "reading-progress", "default").isEmpty());
        QVERIFY(downloads.open(2));
        QTRY_COMPARE(downloads.syncStatus(), QString("unbased"));
        QVERIFY(downloads.syncCanOpenServer());
        QCOMPARE(downloads.syncRemote(), c);
        progress(QString(b).replace("part-b", "wrong"));
        downloads.syncNow();
        QTRY_COMPARE(downloads.syncStatus(), QString("unknown"));
        progress("epubcfi(/6/16!/4/2[section-a]/4/4[part-b],/2,/2/1:2)");
        row.position = QString(c).replace(":0", ":1");
        downloads.syncNow();
        QTRY_COMPARE(downloads.syncStatus(), QString("unbased"));
        QCOMPARE(downloads.syncRemote(), c);
        QVERIFY(downloads.syncCanOpenServer());
        QVERIFY(!downloads.syncCanUpload());

        row.position = c;
        downloads.syncNow();
        QTRY_COMPARE(downloads.syncStatus(), QString("same"));
        QCOMPARE(downloads.syncLocal(), c);
        QCOMPARE(downloads.syncRemote(), c);
        QCOMPARE(ink.openedBooks().size(), 2);
        downloads.setSyncEnabled(false);
        session.signOut();
        QTRY_VERIFY(!session.busy());
    }

    void forwardOnly() { checkChoices(true, false, false, false, true); }

    void wakeCheck() { checkChoices(true, true, false, false, false, true); }

    void wakeReconnect() { checkChoices(true, true, true); }

    void wakeChoiceOffline() { checkChoices(true, true, false, true); }

    void wakeChoice() { checkChoices(true, true); }

    void launchChoice()
    {
        checkChoices(true);
    }

    void optInAndServerChoice()
    {
        checkChoices(false);
    }

private:
    void checkChoices(bool launch, bool wake = false, bool reconnect = false, bool offlineChoice = false,
                      bool forwardOnly = false, bool notice = false)
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Database db(dir.filePath("session.db"));
        FakeServer server;
        const QString url = "/api/v1/books/files/11/progress";
        const QString a = "epubcfi(/6/2!/4/2/3:0)";
        const QString b = "epubcfi(/6/4!/4/2/1:3)";
        const QString c = "epubcfi(/6/4!/4/2/1:5)";
        const QString path = QFINDTESTDATA("../readerbook/sample.epub");
        QFile fixture(path);
        QVERIFY(fixture.open(QIODevice::ReadOnly));
        server.respond("POST", "/api/v1/auth/login", 200, "auth/login-success.json");
        server.respond("POST", "/api/v1/auth/refresh", 200, "auth/refresh-success.json");
        server.respond("POST", "/api/v1/auth/logout", 204);
        server.respondBytes("/api/v1/books/files/11/download", fixture.readAll(), "Choices.epub");
        const auto edition = [&](const QString &hash) {
            const QVariantMap source{{"id", 11}, {"fileHash", hash}};
            server.respondJson("GET", "/api/v1/books/2", 200, QVariantMap{{"files", QVariantList{source}}});
        };
        const auto progress = [&](const QString &cfi) {
            server.respondJson("GET", url, 200, QVariantMap{{"cfi", cfi}, {"percentage", 80}});
        };
        edition(bookFileHash(path));
        progress(b);
        Session session(&db);
        readerdevice::Snapshot row{"default", a};
        Downloads downloads(&session, &db);
        downloads.setReaderDeviceForTest([&](const QString &) { return row; });
        session.signIn(server.url(), "tester", "dummy");
        QTRY_VERIFY(session.signedIn());
        ink.reset({}, false, {});
        const QVariantMap file{{"id", 11}, {"format", "epub"}, {"role", "primary"}};
        downloads.download({{"id", 2}, {"title", "Position"}, {"files", QVariantList{file}}});
        QTRY_COMPARE(downloads.bookId(), -1);
        QVERIFY(downloads.open(2));
        QCOMPARE(downloads.syncStatus(), "off");
        downloads.setSyncEnabled(true);
        QCOMPARE(downloads.syncBooks().size(), 1);
        const auto devicePath = db.bookFiles(2).first();
        if (launch) {
            auto *sync = downloads.findChild<ProgressSync *>();
            QVERIFY(sync);
            sync->opened(2, devicePath);
            QTRY_COMPARE(sync->status, "unbased");
            progress(a);
            sync->check();
            QTRY_COMPARE(sync->status, "same");
            if (forwardOnly) {
                const auto posts = [&] {
                    int count = 0;
                    for (const auto &item : server.requests()) {
                        const auto req = item.toMap();
                        if (req.value("path") == url && req.value("method") == "POST")
                            ++count;
                    }
                    return count;
                };
                const auto compare = [&](const QString &here, const QString &there, double pct) {
                    row.position = here;
                    server.respondJson("GET", url, 200, QVariantMap{{"cfi", there}, {"percentage", pct}});
                    sync->check();
                };
                // Sample EPUB positions A, B and C resolve to 20, 80 and 100%.
                compare(b, a, 80.001);
                QTRY_COMPARE(sync->status, "server");
                QVERIFY(!sync->canUpload());
                compare(b, a, 80);
                QTRY_COMPARE(sync->status, "server");
                QCOMPARE(posts(), 0);
                sync->check(ProgressSync::Upload);
                QTRY_COMPARE(sync->status, "server");
                QCOMPARE(posts(), 0);
                compare(b, b, 10);
                QTRY_COMPARE(sync->status, "same");
                compare(a, b, 10); // higher estimate but earlier actual text
                QTRY_COMPARE(sync->status, "server");
                QVERIFY(!sync->canUpload());
                QCOMPARE(posts(), 0);
                // The firmware is still at A after accepting B.
                // A later web target C must be offered against B, and real
                // reading beyond B must still be eligible for a POST.
                auto state = db.readerCheck(devicePath, "reading-progress", row.profile);
                state.insert("jumpFrom", a);
                state.insert("base", b);
                QVERIFY(db.saveReaderCheck(devicePath, "reading-progress", row.profile, state));
                compare(a, c, 100);
                QTRY_COMPARE(sync->status, "server");
                QCOMPARE(sync->local.cfi, b);
                QCOMPARE(sync->remote.cfi, c);
                QVERIFY(!sync->canUpload());
                QCOMPARE(posts(), 0);
                server.respond("POST", url, 204);
                compare(c, b, 80);
                QTRY_COMPARE(sync->status, "error"); // mock still reports B on readback
                QCOMPARE(posts(), 1);
                return;
            }
            if (wake) {
                int prompts = 0;
                ProgressSync::Answer reply;
                sync->promptWake = [&](const QString &book, const QByteArray &, ProgressSync::Answer answer) {
                    QCOMPARE(book, devicePath);
                    ++prompts;
                    reply = answer;
                };
                row.active = row.reader = true;
                row.suspendMs = 0;
                if (notice)
                    row.utcMs = row.awakeMs = 10000;
                sync->sampleForTest();
                QTRY_COMPARE(sync->status, "same");
                QCOMPARE(prompts, 0);
                if (notice) {
                    int checks = 0, dismissals = 0;
                    std::function<void(bool)> done;
                    sync->showWakeCheck = [&](const QString &, std::function<void(bool)> cb) {
                        ++checks;
                        done = cb;
                        return [&] { ++dismissals; };
                    };
                    // Returning to the reader after a gap is also silent.
                    row.active = false;
                    row.utcMs += 20000;
                    row.awakeMs += 20000;
                    sync->sampleForTest();
                    QTRY_COMPARE(sync->status, "same");
                    row.active = true;
                    sync->sampleForTest();
                    QCOMPARE(checks, 0);
                    QTRY_COMPARE(sync->status, "same");
                    QCOMPARE(prompts, 0);

                    progress(b);
                    row.suspendMs += 2000;
                    sync->sampleForTest();
                    QCOMPARE(checks, 1);
                    const auto old = done;
                    done(true); // cancel with a GET or file verification outstanding
                    QTest::qWait(300);
                    QCOMPARE(prompts, 0);
                    QCOMPARE(sync->status, "pending");
                    sync->sampleForTest();
                    QCOMPARE(checks, 1);
                    row.suspendMs += 2000;
                    QElapsedTimer started;
                    started.start();
                    sync->sampleForTest();
                    QCOMPARE(checks, 2);
                    old(true); // late callback cannot cancel the next check
                    row.active = false; // temporary InkView overlay owns focus
                    sync->sampleForTest();
                    QTRY_COMPARE(dismissals, 1);
                    QVERIFY(started.elapsed() >= 1000);
                    QCOMPARE(prompts, 0);
                    row.active = true;
                    done(true); // even a response ready for display can be discarded
                    QCOMPARE(prompts, 0);
                    row.suspendMs += 2000;
                    sync->sampleForTest();
                    QTRY_COMPARE(dismissals, 2);
                    done(false);
                    QTRY_COMPARE(prompts, 1);
                    QCOMPARE(sync->remote.cfi, b);
                    reply(3, {});
                    progress(a);
                    row.suspendMs += 2000;
                    sync->sampleForTest();
                    QTRY_COMPARE(dismissals, 3);
                    done(false);
                    QTRY_COMPARE(sync->status, "same");
                    QCOMPARE(prompts, 1);
                    QCOMPARE(checks, 4);

                    // A delayed sample during the same reading period must
                    // neither cover the page nor start another request.
                    const auto requests = server.requests().size();
                    row.utcMs += 20000;
                    row.awakeMs += 20000;
                    sync->sampleForTest();
                    QCOMPARE(checks, 4);
                    QCOMPARE(sync->status, "same");
                    QCOMPARE(server.requests().size(), requests);

                    // Focus can return one sample after wake while Wi-Fi is down.
                    progress(b);
                    row.active = false;
                    row.suspendMs += 2000;
                    qputenv("PBOOKORBIT_OFFLINE", "1");
                    sync->sampleForTest();
                    const int beforeFocus = checks;
                    row.awakeMs += 3000;
                    row.utcMs += 3000;
                    row.active = true;
                    sync->sampleForTest();
                    qunsetenv("PBOOKORBIT_OFFLINE");
                    QCOMPARE(beforeFocus, 4);
                    QCOMPARE(sync->status, "offline");
                    QCOMPARE(checks, 5);
                    QCOMPARE(dismissals, 3);
                    row.active = false;
                    sync->sampleForTest();
                    QTRY_COMPARE(dismissals, 4);
                    row.active = true;
                    done(false);
                    QTRY_COMPARE(prompts, 2);
                    QCOMPARE(checks, 5);
                    reply(3, {});

                    // A late return to the book must not interrupt reading.
                    progress(a);
                    row.active = false;
                    row.suspendMs += 2000;
                    sync->sampleForTest();
                    QTRY_COMPARE(sync->status, "same");
                    row.awakeMs += 20000;
                    row.utcMs += 20000;
                    row.active = true;
                    sync->sampleForTest();
                    QTRY_COMPARE(sync->status, "same");
                    QCOMPARE(checks, 5);
                    row.suspendMs += 2000;
                    sync->sampleForTest();
                    QCOMPARE(checks, 6);
                    done(true);
                    for (const auto &request : server.requests())
                        if (request.toMap().value("path") == url)
                            QCOMPARE(request.toMap().value("method").toString(), "GET");
                    return;
                }
                if (reconnect) {
                    // Suspended with an open, inactive reader.
                    row.active = false;
                    sync->sampleForTest();
                    QTRY_COMPARE(sync->status, "same");
                    int connections = 0;
                    std::function<void(bool)> connected;
                    session.connectForTest = [&](auto done) {
                        ++connections;
                        connected = done;
                    };
                    qputenv("PBOOKORBIT_OFFLINE", "1");
                    row.suspendMs += 2000;
                    sync->sampleForTest();
                    sync->sampleForTest();
                    qunsetenv("PBOOKORBIT_OFFLINE");
                    QCOMPARE(connections, 1);
                    QCOMPARE(sync->status, "offline");
                    QVERIFY(connected);
                    connected(true);
                    QTRY_COMPARE(sync->status, "same");
                    QCOMPARE(prompts, 0);
                    session.connectForTest = {};
                    qputenv("PBOOKORBIT_OFFLINE", "1");
                    row.suspendMs += 2000;
                    sync->sampleForTest();
                    qunsetenv("PBOOKORBIT_OFFLINE");
                    QCOMPARE(sync->status, "offline");
                    progress(b);
                    const int beforeWake = server.requests().size();
                    // Wi-Fi is back but the first details GET gets no HTTP reply.
                    server.setReachable(false);
                    row.active = true;
                    sync->sampleForTest();
                    QTRY_VERIFY(!session.online() && !session.busy());
                    QCOMPARE(prompts, 0);
                    QCOMPARE(sync->status, "offline");
                    server.setReachable(true);
                    // No page turn, task change or manual sync. The next
                    // normal observer tick must recover and prompt once.
                    QTRY_COMPARE_WITH_TIMEOUT(prompts, 1, 8500);
                    QCOMPARE(sync->status, "server");
                    QCOMPARE(sync->remote.cfi, b);
                    QCOMPARE(ink.openedBooks().size(), 1);
                    int refreshes = 0;
                    for (const auto &item : server.requests().mid(beforeWake)) {
                        const auto req = item.toMap();
                        if (req.value("path") == "/api/v1/auth/refresh")
                            ++refreshes;
                        if (req.value("path") == url)
                            QCOMPARE(req.value("method").toString(), "GET");
                    }
                    QCOMPARE(refreshes, 1);
                    reply(3, {});
                    return;
                }
                progress(b);
                row.suspendMs += 2000;
                sync->sampleForTest();
                QTRY_COMPARE(prompts, 1);
                QCOMPARE(ink.openedBooks().size(), 1);
                reply(3, {});
                sync->check();
                QTRY_COMPARE(sync->status, "server");
                QCOMPARE(prompts, 1);
                const auto state = [&] {
                    return db.readerCheck(devicePath, "reading-progress", "default");
                };
                QVERIFY(state().value("sessionConflict").toBool());
                row.suspendMs += 2000;
                sync->sampleForTest();
                QTRY_COMPARE(prompts, 2);
                progress(c);
                int steps = 0;
                QString target;
                bool verified = true;
                const auto service = [&](const QString &cfi, const std::function<bool()> &current) {
                    target = cfi;
                    verified &= current();
                    if (++steps == 1) {
                        row.reader = row.active = false;
                        row.position = b; // regular close saves the reader's last page
                        return QString();
                    }
                    return QString(offlineChoice ? "rc=1 close=confirmed open=foreground"
                                                 : "rc=0 close=confirmed open=foreground");
                };
                row.position = b;
                reply(2, service);
                QCOMPARE(steps, 0); // local position changed while the dialog was visible
                QVERIFY(!state().contains("opening"));
                row.position = a;
                QCOMPARE(ink.openedBooks().size(), 1);
                QCOMPARE(state().value("base").toString(), a);
                row.suspendMs += 2000;
                sync->sampleForTest();
                QTRY_COMPARE(prompts, 3);
                QCOMPARE(sync->remote.cfi, c);
                reply(2, [](const QString &, const std::function<bool()> &) {
                    return QString("lost close=requested lookup=present task=running entry=book");
                });
                QTRY_VERIFY(state().value("wakeRetry").toBool());
                QVERIFY(!state().contains("opening"));
                QVERIFY(state().value("sessionConflict").toBool());
                row.active = false;
                sync->sampleForTest();
                QTRY_COMPARE(sync->status, "conflict");
                QCOMPARE(prompts, 3);
                row.active = true;
                sync->sampleForTest();
                QTRY_COMPARE(prompts, 4);
                QCOMPARE(sync->remote.cfi, c);
                reply(2, [](const QString &, const std::function<bool()> &) {
                    return QString("open-timeout close=confirmed");
                });
                QTRY_VERIFY(state().value("wakeRetry").toBool());
                sync->sampleForTest(); // same task stayed active, no foreground transition
                QTRY_COMPARE(prompts, 5);
                QCOMPARE(sync->remote.cfi, c);
                row.utcMs = 1797700000000;
                row.awakeMs = 10000;
                sync->enableSessions(true);
                row.utcMs += 12000;
                row.awakeMs += 12000;
                sync->sampleForTest();
                row.active = false;
                sync->sampleForTest();
                QCOMPARE(db.pendingSessions(session.downloadAccount()).size(), 1);
                row.active = true;
                progress(b); // a new web change must not replace the displayed CFI
                const auto beforeChoice = server.requests().size();
                if (offlineChoice)
                    qputenv("PBOOKORBIT_OFFLINE", "1");
                reply(2, service);
                const bool completed = QTest::qWaitFor([&] { return sync->status == "pending"; }, 5000);
                if (offlineChoice)
                    qunsetenv("PBOOKORBIT_OFFLINE");
                QVERIFY(completed);
                QCOMPARE(server.requests().size(), beforeChoice);
                QVERIFY(!state().contains("opening"));
                QVERIFY(!state().contains("wakeRetry"));
                QCOMPARE(steps, 2);
                QVERIFY(db.pendingSessions(session.downloadAccount()).isEmpty());
                QCOMPARE(sync->sessionCount, 0);
                sync->enableSessions(false);
                QVERIFY(verified);
                QCOMPARE(target, c);
                QCOMPARE(ink.openedBooks().size(), 1);
                row.active = row.reader = true;
                QCOMPARE(state().value("base").toString(), c);
                QCOMPARE(state().value("jumpFrom").toString(), b);
                QVERIFY(!state().value("sessionConflict").toBool());
                progress(c);
                sync->check();
                QTRY_COMPARE(sync->status, "same");
                QCOMPARE(sync->local.cfi, c);
                QCOMPARE(prompts, 5);
                // The post-close value B can outlive a monitor gap
                // and multiple wakes. Neither event invalidates target C.
                row.utcMs += 60000;
                sync->sampleForTest();
                QTRY_COMPARE(sync->status, "same");
                row.suspendMs += 2000;
                sync->sampleForTest();
                QTRY_COMPARE(sync->status, "same");
                QCOMPARE(prompts, 5);
                QCOMPARE(state().value("jumpFrom").toString(), b);
                // A fresh web change can even match the stale native CFI.
                progress(b);
                row.suspendMs += 2000;
                sync->sampleForTest();
                QTRY_COMPARE(prompts, 6);
                QCOMPARE(sync->local.cfi, c);
                QCOMPARE(sync->remote.cfi, b);
                reply(3, {});
                row.position = c;
                progress(c);
                sync->check();
                QTRY_COMPARE(sync->status, "same");
                QVERIFY(!state().contains("jumpFrom"));
                QVERIFY(!state().value("sessionConflict").toBool());
                for (const auto &request : server.requests())
                    if (request.toMap().value("path") == url)
                        QCOMPARE(request.toMap().value("method").toString(), "GET");
                progress(b);
                row.suspendMs += 2000;
                sync->sampleForTest();
                QTRY_COMPARE(prompts, 7);
                server.respond("POST", url, 204);
                reply(1, {});
                QTRY_COMPARE(sync->status, "error"); // readback still B
                QVERIFY(state().value("sessionConflict").toBool());
                QCOMPARE(ink.openedBooks().size(), 1);
                return;
            }
            auto reply = [](const QTemporaryDir &folder, int button) {
                QFile f(folder.filePath("choice"));
                QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::NewOnly));
                QCOMPARE(f.write(QByteArray::number(button) + '\n'), 2);
            };
            auto result = [](const QTemporaryDir &folder) {
                QFile f(folder.filePath("result"));
                return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
            };
            QTemporaryDir offline;
            qputenv("PBOOKORBIT_OFFLINE", "1");
            sync->requestOpen(devicePath, offline.path());
            qunsetenv("PBOOKORBIT_OFFLINE");
            QCOMPARE(result(offline), "local\n");
            progress(b);
            row.position = c;
            QTemporaryDir conflict;
            sync->requestOpen(devicePath, conflict.path());
            QTRY_VERIFY(QFile::exists(conflict.filePath("choosing")));
            QVERIFY(result(conflict).isEmpty());
            progress(a); // stale decision must not replace a changed server position
            reply(conflict, 1);
            QTRY_COMPARE(result(conflict), "local\n");
            progress(b);
            QTemporaryDir cancel;
            sync->requestOpen(devicePath, cancel.path());
            QTRY_VERIFY(QFile::exists(cancel.filePath("choosing")));
            reply(cancel, 3);
            QTRY_COMPARE(result(cancel), "local\n");
            QTemporaryDir accept;
            sync->requestOpen(devicePath, accept.path());
            QTRY_VERIFY(QFile::exists(accept.filePath("choosing")));
            reply(accept, 2);
            QTRY_COMPARE(result(accept), (prefix + b + "\n").toUtf8());
            // The foreground dialog can need time to release the display.
            QTest::qWait(1800);
            QFile ack(accept.filePath("accepted"));
            QVERIFY(ack.open(QIODevice::WriteOnly));
            ack.close();
            QTRY_COMPARE(sync->status, "pending");
            sync->check();
            QTRY_COMPARE(sync->status, "same"); // accepted target despite stale firmware CFI
            QCOMPARE(sync->local.cfi, b);
            // A real reopen while the firmware still stores C needs B
            // again, without a second choice or converting C into a POST.
            QTemporaryDir reopen;
            sync->requestOpen(devicePath, reopen.path());
            QTRY_COMPARE(result(reopen), (prefix + b + "\n").toUtf8());
            QVERIFY(!QFile::exists(reopen.filePath("choosing")));
            QFile reopened(reopen.filePath("accepted"));
            QVERIFY(reopened.open(QIODevice::WriteOnly));
            reopened.close();
            QTRY_COMPARE(sync->status, "pending");
            sync->check();
            QTRY_COMPARE(sync->status, "same");
            QCOMPARE(db.readerCheck(devicePath, "reading-progress", "default").value("jumpFrom").toString(), c);
            QCOMPARE(sync->local.cfi, b);
            row.utcMs = 1797700000000;
            row.awakeMs = 10000;
            row.suspendMs = 0;
            row.reader = row.active = true;
            qputenv("PBOOKORBIT_OFFLINE", "1");
            sync->enableSessions(true);
            row.utcMs += 12000;
            row.awakeMs += 12000;
            sync->sampleForTest();
            row.active = false;
            sync->sampleForTest();
            const auto payload = db.pendingSessions(session.downloadAccount()).value(0)
                                     .toMap().value("payload").toMap();
            sync->enableSessions(false);
            qunsetenv("PBOOKORBIT_OFFLINE");
            QCOMPARE(payload.value("startPosition").toString(), b);
            QVERIFY(payload.value("awaitPosition").toBool());
            row.position = b;
            sync->check();
            QTRY_COMPARE(sync->status, "same");
            progress(a); // remote moved backwards
            row.active = row.reader = true;
            row.suspendMs = 1200;
            sync->sampleForTest();
            QTRY_COMPARE(sync->status, "server");
            QCOMPARE(ink.openedBooks().size(), 1); // no forced reopen on wake
            row.active = row.reader = false;
            const auto countPath = [&](const QString &endpoint) {
                int n = 0;
                for (const auto &request : server.requests())
                    if (request.toMap().value("path") == endpoint)
                        ++n;
                return n;
            };
            const int detailsBefore = countPath("/api/v1/books/2");
            const int progressBefore = countPath(url);
            QTemporaryDir back;
            sync->requestOpen(devicePath, back.path());
            QTRY_COMPARE(result(back), (prefix + a + "\n").toUtf8());
            QCOMPARE(countPath("/api/v1/books/2") - detailsBefore, 1);
            QCOMPARE(countPath(url) - progressBefore, 2);
            QVERIFY(back.remove()); // shell timed out, no receipt
            QTRY_COMPARE(sync->status, "server");
            QCOMPARE(db.readerCheck(devicePath, "reading-progress", "default").value("base").toString(), b);
            QVERIFY(!QFile::exists(back.filePath("choosing")));
            for (const auto &request : server.requests())
                if (request.toMap().value("path") == url)
                    QCOMPARE(request.toMap().value("method").toString(), "GET");

            row.position = c;
            QTemporaryDir keep;
            sync->requestOpen(devicePath, keep.path());
            QTRY_VERIFY(QFile::exists(keep.filePath("choosing")));
            server.respond("POST", url, 204);
            reply(keep, 1);
            QTRY_COMPARE(result(keep), "local\n");
            // The reader is released before the POST finishes. The fake
            // server still returns A, so the conflict must remain held.
            QTRY_COMPARE(sync->status, "error");
            QVERIFY(db.readerCheck(devicePath, "reading-progress", "default")
                        .value("sessionConflict").toBool());
            int posts = 0;
            for (const auto &request : server.requests())
                if (request.toMap().value("path") == url && request.toMap().value("method") == "POST")
                    ++posts;
            QCOMPARE(posts, 1);
            return;
        }
        downloads.syncSelect(devicePath);
        QTRY_COMPARE(downloads.syncStatus(), QString("unbased"));
        QVERIFY(db.readerCheck(devicePath, "reading-progress", "default").isEmpty());
        QVERIFY(downloads.open(2));
        QTRY_COMPARE(downloads.syncStatus(), QString("unbased"));
        QVERIFY(downloads.syncCanOpenServer());
        progress(c);
        downloads.syncUseLocal(); // stale confirmation must not overwrite C
        QTRY_COMPARE(downloads.syncStatus(), QString("unbased"));
        QCOMPARE(downloads.syncRemote(), c);
        downloads.syncUseServer();
        QTRY_COMPARE(downloads.syncStatus(), QString("pending"));
        QCOMPARE(ink.openedBooks().size(), 3);
        QCOMPARE(ink.openedBooks().last().toMap().value("parameters").toString(),
                 "-force_read_position|pbr:/webkit?##" + c);
        row.position = c;
        downloads.syncNow();
        QTRY_COMPARE(downloads.syncStatus(), QString("same"));
        row.position = a;
        progress(b);
        downloads.syncNow();
        QTRY_COMPARE(downloads.syncStatus(), QString("conflict"));
        row.reader = true;
        downloads.syncUseServer();
        QTRY_COMPARE(downloads.syncStatus(), QString("conflict"));
        QCOMPARE(ink.openedBooks().size(), 3);
        edition("wrong");
        downloads.syncNow();
        QTRY_COMPARE(downloads.syncStatus(), QString("unsupported"));
        edition(bookFileHash(path));
        row.position = b;
        server.hold("GET", url);
        downloads.syncNow();
        QTRY_COMPARE(downloads.syncStatus(), QString("checking"));
        downloads.setSyncEnabled(false);
        server.release("GET", url);
        QCOMPARE(downloads.syncStatus(), "off");
        downloads.setSyncEnabled(true);
        QTRY_COMPARE(downloads.syncStatus(), QString("same"));
        session.signOut();
        QTRY_VERIFY(!session.busy());
        QCOMPARE(downloads.syncStatus(), "off");
        session.signIn(server.url(), "other", "dummy");
        QTRY_VERIFY(session.signedIn());
        QVERIFY(!downloads.syncEnabled());
        for (const auto &request : server.requests()) {
            if (request.toMap().value("path") == url)
                QCOMPARE(request.toMap().value("method").toString(), "GET");
        }
    }
};

QTEST_MAIN(TestReaderCompare)
#include "tst_readercompare.moc"
