#include "core/progresssync.h"
#include "core/bookfinder.h"
#include "core/database.h"
#include "core/readerpayload.h"
#include "core/session.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QPointer>
#include <QThread>
#include <memory>

namespace {
// Reject legacy time-only records and settled intervals without a
// forward endpoint before doing any network work. Provisional rows must
// wait for the firmware, even if both CFIs currently look identical.
bool discardable(const QVariantMap &data)
{
    if (data.value("awaitPosition").toBool())
        return false;
    return data.value("timeOnly").toBool() || data.value("unknownStart").toBool()
        || !ReaderTime::laterText(data.value("endPosition").toString(),
                                  data.value("startPosition").toString());
}

QString preference(const QString &owner) { return "reading-sessions-v1/" + owner; }
}

void ProgressSync::resetSessions()
{
    ++sessionRun;
    sessionRetry.stop();
    sendingSession.clear();
    skippedSessions.clear();
    waitingFiles.clear();
    closedSince.clear();
    reading = {};
    readingProfile.clear();
    sessionsEnabled = false;
    sessionSeconds = sessionCount = 0;
    sessionStatus = "idle";
    emit sessionsChanged();
}

void ProgressSync::restoreSessions()
{
    sessionsEnabled = db->flag(preference(owner));
    if (sessionsEnabled)
        retrySessions();
}

void ProgressSync::enableSessions(bool value)
{
    if (!enabled || queued || owner.isEmpty() || owner != account() || sessionsEnabled == value)
        return;
    db->setFlag(preference(owner), value);
    if (!value) {
        resetSessions();
        db->clearSessions(owner);
        trace("sessions=disabled");
        return;
    }
    restoreSessions();
    if (sessionsEnabled && timer.isActive())
        measure(read(path));
}

void ProgressSync::setSessionStatus(const QString &value)
{
    sessionStatus = value;
    trace(QString("sessions=%1 pending=%2").arg(value).arg(sessionCount));
    emit sessionsChanged();
}

// Do not use a remote jump to resolve a previous interval. A settled
// session with real progress remains eligible after conflict resolution.
bool ProgressSync::discardWaiting(const QString &file, const QString &userProfile)
{
    if (!waitingFiles.contains(file))
        return true;
    bool otherProfile = false;
    for (const auto &item : db->pendingSessions(owner)) {
        const auto row = item.toMap();
        const auto data = row.value("payload").toMap();
        if (row.value("path") != file || !data.value("awaitPosition").toBool())
            continue;
        if (row.value("profile") != userProfile) {
            otherProfile = true;
            continue;
        }
        const auto id = data.value("sessionId").toString();
        if (!db->removeSession(owner, id)) {
            setSessionStatus("error");
            return false;
        }
        closedSince.remove(id);
    }
    if (!otherProfile)
        waitingFiles.remove(file);
    sessionCount = db->pendingSessions(owner).size();
    if (sendingSession.isEmpty()) {
        setSessionStatus(sessionCount ? "queued" : "no-progress");
        if (sessionCount)
            QTimer::singleShot(0, this, &ProgressSync::flushSessions);
    } else {
        emit sessionsChanged();
    }
    return true;
}

void ProgressSync::sessionJump(const QString &from, const QString &to)
{
    auto *tracker = queued ? qobject_cast<ProgressSync *>(parent()) : this;
    if (!tracker || tracker->owner != owner)
        return;
    tracker->discardWaiting(path, profile);
    if (tracker->path != path || tracker->profile != profile)
        return;
    tracker->reading = {};
    tracker->jumpFrom = from;
    tracker->jumpTo = to;
}

void ProgressSync::measure(const readerdevice::Snapshot &row)
{
    if (!sessionsEnabled || queued || !enabled || fileId <= 0 || owner != account()
            || wakeStep || confirming)
        return;
    if (readingProfile != row.profile) {
        reading = {};
        readingProfile = row.profile;
    }
    const bool active = row.reader && row.active && !row.profile.isEmpty() && row.issue.isEmpty();
    // A remote jump is not time spent reading the skipped pages.
    const auto measured = !jumpTo.isEmpty() && row.position == jumpFrom ? jumpTo : row.position;
    if (row.position != jumpFrom || row.profile != profile) {
        jumpFrom.clear();
        jumpTo.clear();
    }
    const auto span = reading.observe(row.utcMs, row.awakeMs, active,
                                      row.profile == profile ? measured : row.position);
    if (!span || span->endMs - span->startMs < 10000)
        settlePositions(path, row);
    if (!span)
        return;

    sessionSeconds = int((span->endMs - span->startMs) / 1000);
    if (sessionSeconds < 10) {
        if (!sessionCount)
            setSessionStatus("short");
        return;
    }

    // Persist first, even offline. Local CFIs never enter the session request.
    const bool waiting = span->startPosition == span->endPosition || waitingFiles.contains(path);
    if (!waiting && !ReaderTime::laterText(span->endPosition, span->startPosition)) {
        trace("session=backward");
        if (!sessionCount)
            setSessionStatus("no-progress");
        return;
    }
    QVariantMap data{
        {"awaitPosition", waiting},
        {"sessionId", QUuid::createUuid().toString(QUuid::WithoutBraces)},
        {"startMs", span->startMs}, {"endMs", span->endMs},
        {"startPosition", span->startPosition}, {"endPosition", span->endPosition},
        {"durationSeconds", sessionSeconds}
    };
    if (waiting && !jumpFrom.isEmpty() && span->startPosition == jumpTo)
        data.insert("priorToJump", jumpFrom);
    if (!valid(generation) || !db->enqueueSession(owner, path, readingProfile, data)) {
        setSessionStatus("error");
        return;
    }
    ++sessionCount;
    verifiedRun = -1;
    trace(QString("session=measured seconds=%1").arg(sessionSeconds));
    if (waiting) {
        waitingFiles.insert(path);
        trace("session=await-position");
        settlePositions(path, row);
    }
    if (sendingSession.isEmpty())
        setSessionStatus(!online() ? "offline" : waitingFiles.contains(path) ? "position" : "queued");
    else
        emit sessionsChanged();
    // Give the simultaneous progress check priority on memory-limited devices.
    QTimer::singleShot(0, this, &ProgressSync::flushSessions);
}

// Only provisional entries can be changed. Freeze the payload before the first
// request so an ambiguous response cannot change what a UUID means on retry.
void ProgressSync::settlePositions(const QString &file, const readerdevice::Snapshot &row)
{
    if (!sessionsEnabled || !enabled || owner != account() || !waitingFiles.contains(file)
            || (file == path && (wakeStep || confirming))
            || row.profile.isEmpty() || !row.issue.isEmpty() || !ReaderTime::textPosition(row.position) || row.awakeMs < 0)
        return;

    QVariantList matching;
    bool otherProfile = false;
    for (const auto &item : db->pendingSessions(owner)) {
        const auto entry = item.toMap();
        const auto data = entry.value("payload").toMap();
        if (entry.value("path") != file || !data.value("awaitPosition").toBool())
            continue;
        if (entry.value("profile") == row.profile)
            matching.append(data);
        else
            otherProfile = true;
    }
    if (matching.isEmpty())
        return;

    auto newest = matching.last().toMap();
    const auto id = newest.value("sessionId").toString();
    // Sleep and task switches can leave the old CFI visible for minutes.
    // Only use a grace period once the native task has actually disappeared.
    // A delayed save can still show the last position from before a
    // remote launch. It is not evidence that the reader went backwards.
    const bool changed = row.position != newest.value("startPosition").toString()
        && row.position != newest.value("priorToJump").toString();
    const bool reopened = row.reader && closedSince.contains(id);
    if (!changed && !reopened) {
        if (row.reader)
            return;
        if (!closedSince.contains(id) || closedSince.value(id) > row.awakeMs)
            closedSince.insert(id, row.awakeMs);
        if (row.awakeMs - closedSince.value(id) < 9000)
            return;
    }
    if (changed && !reopened && file == path && readingProfile == row.profile
            && reading.hasMeasuredInterval())
        return;
    // A single saved endpoint cannot establish individual progress for
    // multiple intervals. Never assign all the progress to the last one.
    if (reopened || !changed || matching.size() != 1 || newest.value("unknownStart").toBool()
            || newest.value("timeOnly").toBool()
            || !ReaderTime::laterText(row.position, newest.value("startPosition").toString())) {
        trace("session=discard-unproven");
        discardWaiting(file, row.profile);
        if (changed && !reopened && file == path && readingProfile == row.profile)
            reading.rebase(row.position);
        return;
    }
    newest.insert("endPosition", row.position);
    newest.remove("awaitPosition");
    if (!db->updatePendingSession(owner, id, newest))
        return setSessionStatus("error");
    if (file == path && readingProfile == row.profile)
        reading.rebase(row.position);
    closedSince.remove(id);
    if (!otherProfile)
        waitingFiles.remove(file);
    trace("session=position-saved");
    // finish() drains queued sessions as soon as the parallel progress
    // comparison completes. Do not stay in "position" until the retry timer.
    if (sendingSession.isEmpty() && sessionStatus == "position")
        setSessionStatus(online() ? "queued" : "offline");
    QTimer::singleShot(0, this, &ProgressSync::flushSessions);
}

void ProgressSync::retrySessions()
{
    if (!sessionsEnabled || owner != account())
        return;
    sessionRetry.stop();
    skippedSessions.clear();
    const auto entries = db->pendingSessions(owner);
    sessionCount = entries.size();
    waitingFiles.clear();
    for (const auto &item : entries) {
        const auto entry = item.toMap();
        const auto data = entry.value("payload").toMap();
        if (data.value("awaitPosition").toBool())
            waitingFiles.insert(entry.value("path").toString());
        else if (discardable(data)) {
            if (!db->removeSession(owner, data.value("sessionId").toString()))
                return setSessionStatus("error");
            --sessionCount;
            trace("session=discard-legacy");
        }
    }
    if (sessionCount && !sessionSeconds)
        sessionSeconds = entries.last().toMap().value("payload").toMap().value("durationSeconds").toInt();
    if (sendingSession.isEmpty()) {
        verifiedRun = -1;
        setSessionStatus(sessionCount ? "queued" : entries.isEmpty() ? "idle" : "no-progress");
        if (sessionCount)
            QTimer::singleShot(0, this, &ProgressSync::flushSessions);
    }
}

void ProgressSync::sessionResult(const QString &result)
{
    if (result == "sent" || result == "no-progress") {
        if (!db->removeSession(owner, sendingSession)) {
            sessionResult("error");
            return;
        }
    } else {
        skippedSessions.insert(sendingSession);
    }
    sendingSession.clear();
    sessionCount = db->pendingSessions(owner).size();
    setSessionStatus(result);
    if (sessionCount)
        QTimer::singleShot(0, this, &ProgressSync::flushSessions);
}

void ProgressSync::flushSessions()
{
    if (!enabled || !sessionsEnabled || !sessionCount || !sendingSession.isEmpty() || owner != account())
        return;
    if (!online()) {
        if (sessionStatus != "offline")
            setSessionStatus("offline");
        // An earlier server failure can leave Session offline even after Wi-Fi
        // is back. Only reconnect when the device already has a network.
        if (!session->online() && session->networkConnected() && !session->busy())
            session->goOnline();
        sessionRetry.start(30000);
        return;
    }
    if (busy) {
        sessionRetry.start(5000);
        return;
    }
    sessionRetry.stop();
    const auto rows = db->pendingSessions(owner);
    sessionCount = rows.size();
    if (!sessionCount)
        return setSessionStatus("idle");

    bool held = false, comparing = false;
    // A book awaiting its own profile or a repaired download cannot block others.
    for (const auto &row : rows) {
        const auto entry = row.toMap();
        const auto payload = entry.value("payload").toMap();
        const auto hold = sessionHold(entry.value("path").toString(), entry.value("profile").toString());
        if (hold == Hold::Conflict) {
            held = true;
            continue;
        }
        if (payload.value("awaitPosition").toBool())
            continue;
        if (hold == Hold::Comparing) {
            comparing = true;
            continue;
        }
        const auto id = payload.value("sessionId").toString();
        if (skippedSessions.contains(id))
            continue;
        sendingSession = id;
        processSession(entry);
        return;
    }
    if (held || comparing) {
        const QString state = held ? "conflict" : "queued";
        if (sessionStatus != state)
            setSessionStatus(state);
        if (!skippedSessions.isEmpty())
            sessionRetry.start(120000);
        return;
    }
    if (!waitingFiles.isEmpty() && skippedSessions.isEmpty()) {
        if (sessionStatus != "position")
            setSessionStatus("position");
        return;
    }
    if (sessionStatus != "error" && sessionStatus != "unsupported")
        setSessionStatus("queued");
    sessionRetry.start(120000);
}

void ProgressSync::processSession(const QVariantMap &entry)
{
    const auto file = entry.value("path").toString();
    const auto userProfile = entry.value("profile").toString();
    const int book = entry.value("bookId").toInt();
    const int source = entry.value("fileId").toInt();
    const auto data = entry.value("payload").toMap();
    const ReaderTime::Span span{data.value("startMs").toLongLong(), data.value("endMs").toLongLong(),
                                data.value("startPosition").toString(), data.value("endPosition").toString()};
    if (discardable(data))
        return sessionResult("no-progress");
    const auto sha = db->readerCheck(file, "download", "source").value("sha256").toString();
    const auto id = sendingSession;
    if (id.isEmpty() || userProfile.isEmpty() || read(file).profile != userProfile || sha.size() != 64
            || source <= 0 || book <= 0 || span.startMs <= 0 || span.endMs <= span.startMs)
        return sessionResult("unsupported");

    const int run = ++sessionRun;
    const auto editionRun = generation;
    const bool justVerified = file == path && fileId == source && verifiedRun == editionRun;
    const auto fingerprint = bookFileHash(file);
    const auto modified = QFileInfo(file).lastModified();
    if (fingerprint.isEmpty())
        return sessionResult("unsupported");

    QPointer<ProgressSync> self(this);
    const auto alive = [self, run, id] {
        return self && self->sessionRun == run && self->sendingSession == id && self->enabled
            && self->sessionsEnabled && self->owner == self->account();
    };
    const auto current = [=] {
        return alive() && self->online() && self->sessionHold(file, userProfile) == Hold::None
            && self->db->epubFileId(book, file, self->owner) == source
            && self->read(file).profile == userProfile && QFileInfo(file).lastModified() == modified
            && bookFileHash(file) == fingerprint;
    };
    const auto failed = [alive, self, file, userProfile](int code, const QString &) {
        if (!alive())
            return;
        // The progress check can start while hashing or refreshing the
        // access token. A deferred request remains eligible after release.
        if (self->sessionHold(file, userProfile) != Hold::None) {
            self->sendingSession.clear();
            self->setSessionStatus("queued");
            QTimer::singleShot(0, self, &ProgressSync::flushSessions);
            return;
        }
        self->trace(QString("session=request-error code=%1").arg(code));
        self->sessionResult(self->online() ? "error" : "offline");
    };

    setSessionStatus("sending");
    auto payload = std::make_shared<QVariantMap>();
    auto noProgress = std::make_shared<bool>(false);
    auto *thread = QThread::create([file, sha, id, span, payload, noProgress] {
        QFile epub(file);
        QCryptographicHash digest(QCryptographicHash::Sha256);
        if (epub.size() <= 0 || epub.size() > 16 * 1024 * 1024 || !epub.open(QIODevice::ReadOnly)
                || !digest.addData(&epub) || QString::fromLatin1(digest.result().toHex()) != sha)
            return;
        *payload = readerPayload(file, span, id, noProgress.get());
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    connect(thread, &QThread::finished, this, [=] {
        if (!alive())
            return;
        if (!current())
            return failed(0, {});
        if (*noProgress)
            return self->sessionResult("no-progress");
        if (payload->value("progressDelta").toDouble() <= 0 || !payload->contains("endProgress"))
            return self->sessionResult("unsupported");
        const auto send = [=] {
            self->session->guardedRequest("POST", QString("/books/files/%1/sessions").arg(source),
                QJsonDocument(QJsonObject::fromVariantMap(*payload)), [alive, self](const QByteArray &) {
                    if (alive())
                        self->sessionResult("sent");
                }, failed, current);
        };
        if (justVerified && self->verifiedRun == editionRun && self->generation == editionRun
                && self->hash == fingerprint)
            return send();
        self->session->guardedRequest("GET", QString("/books/%1").arg(book), {}, [=](const QByteArray &bytes) {
            if (!alive())
                return;
            const auto files = QJsonDocument::fromJson(bytes).object().value("files").toArray();
            for (const auto &item : files) {
                const auto f = item.toObject();
                if (f.value("id").toInt() == source && f.value("fileHash").toString() == fingerprint)
                    return send();
            }
            self->sessionResult("unsupported");
        }, failed, current);
    });
    thread->start();
}
