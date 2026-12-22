#pragma once

#include "core/database.h"
#include <QTemporaryDir>
#include <QTest>

inline void checkSessionQueue()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString file = directory.filePath("sessions.db");
    const QVariantMap older{{"sessionId", "z"}, {"durationSeconds", 16}, {"progressDelta", -0.5}};
    const QVariantMap newer{{"sessionId", "a"}, {"durationSeconds", 20}, {"progressDelta", 1.25}};
    {
        Database db(file);
        db.saveBook(1, {{"id", 1}});
        db.saveBook(2, {{"id", 2}});
        db.addBookFile(1, "first.epub");
        db.addBookFile(2, "second.epub");
        db.recordEpubSource("first.epub", "alice", 11);
        db.recordEpubSource("second.epub", "bob", 22);

        QVERIFY(!db.enqueueSession("alice", "second.epub", "default", older));
        QVERIFY(!db.enqueueSession("alice", "first.epub", "", older));
        QVERIFY(!db.enqueueSession("alice", "first.epub", "default", {}));
        QVERIFY(db.enqueueSession("alice", "first.epub", "default", older));
        QVERIFY(!db.enqueueSession("alice", "first.epub", "default", older));
        QVERIFY(!db.enqueueSession("alice", "first.epub", "other", {{"sessionId", "z"}}));
        QVERIFY(db.enqueueSession("alice", "first.epub", "other", newer));
        QVERIFY(db.enqueueSession("bob", "second.epub", "default", older));
    }

    Database db(file);
    const auto rows = db.pendingSessions("alice");
    QCOMPARE(rows.size(), 2);
    const auto firstRow = rows.first().toMap();
    QCOMPARE(firstRow.value("path").toString(), QString("first.epub"));
    QCOMPARE(firstRow.value("profile").toString(), QString("default"));
    QCOMPARE(firstRow.value("bookId").toInt(), 1);
    QCOMPARE(firstRow.value("fileId").toInt(), 11);
    QCOMPARE(firstRow.value("payload").toMap(), older);
    QCOMPARE(rows.last().toMap().value("profile").toString(), QString("other"));
    QCOMPARE(rows.last().toMap().value("payload").toMap(), newer);

    QVERIFY(!db.removeSession("bob", "a"));
    QVERIFY(db.removeSession("alice", "z"));
    QVERIFY(!db.removeSession("alice", "z"));
    QCOMPARE(db.pendingSessions("alice").size(), 1);
    db.clearSessions("alice");
    QVERIFY(db.pendingSessions("alice").isEmpty());
    QCOMPARE(db.pendingSessions("bob").size(), 1);

    db.removeBookFile("second.epub");
    QVERIFY(!db.enqueueSession("bob", "second.epub", "default", newer));
    db.addBookFile(2, "second.epub");
    db.recordEpubSource("second.epub", "bob", 23);
    QVERIFY(db.pendingSessions("bob").isEmpty());
    QVERIFY(db.enqueueSession("bob", "second.epub", "default", older));
    QCOMPARE(db.pendingSessions("bob").first().toMap().value("fileId").toInt(), 23);
}
