#include "core/progresssync.h"
#include "core/bookfinder.h"
#include "core/database.h"
#include "core/epublink.h"
#include <QDateTime>
#include "core/session.h"
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QPointer>
#include <QThread>
#include <memory>
#include <utility>
#include <inkview.h>

namespace {
const QString space = "reading-progress";
QString setting(const QString &owner) { return space + "/" + owner; }
bool choice(const QString &state)
{
    return state == "local" || state == "conflict" || state == "unbased" || state == "server" || state == "pending";
}

bool emptyProgress(const QJsonObject &reply)
{
    if (!reply.value("cfi").isNull() || reply.value("percentage").toDouble(-1) != 0)
        return false;
    for (const auto key : {"pageNumber", "positionSeconds", "mediaOverlayFragment", "textUpdatedAt",
                           "koboLocationValue", "koreaderProgress", "narrationPercentage"}) {
        if (reply.contains(key) && !reply.value(key).isNull())
            return false;
    }
    return true;
}

double uploadPercent(double value)
{
    return qRound(value * 100) / 100.0;
}

bool advances(const readerbook::Location &local, const readerbook::Location &remote)
{
    // The web reader and the device can estimate percentages differently.
    // Neither the actual text position nor the wire value may go backwards.
    const auto &limit = remote.rangeEnd.isEmpty() ? remote.cfi : remote.rangeEnd;
    return remote.percentage >= 0 && local.percentage > remote.percentage
        && uploadPercent(local.percentage) > remote.percentage && ReaderTime::laterText(local.cfi, limit);
}
}

ProgressSync::ProgressSync(QObject *parent, Session *session, Database *db, std::function<QString()> account, bool queued)
    : QObject(parent), session(session), db(db), account(std::move(account)), queued(queued)
{
    if (queued)
        return;
    sessionRetry.setSingleShot(true);
    connect(&sessionRetry, &QTimer::timeout, this, &ProgressSync::retrySessions);
    scanner.setInterval(6000);
    connect(&scanner, &QTimer::timeout, this, &ProgressSync::scan);
    connect(&scanner, &QTimer::timeout, this, [this] {
        // A book switch must not strand a session awaiting the previous reader.
        const auto files = waitingFiles;
        for (const auto &file : files)
            if (file != path || !timer.isActive())
                settlePositions(file, read(file));
    });
    timer.setInterval(3000);
    settle.setSingleShot(true);
    settle.setInterval(650);
    connect(&timer, &QTimer::timeout, this, &ProgressSync::observe);
    connect(&settle, &QTimer::timeout, this, [this] { check(); });
    connect(session, &Session::ended, this, &ProgressSync::reset);
    connect(session, &Session::started, this, &ProgressSync::restore);
    connect(session, &Session::onlineChanged, this, [this] {
        if (wakePending && !this->session->online())
            connected = false;
        if (sessionsEnabled && online() && sessionStatus == "offline")
            sessionRetry.start(500);
        if (enabled && !cancelledWake && !path.isEmpty() && online() && !connected)
            settle.start();
    });
    if (auto *gui = qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        connect(gui, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (enabled && state == Qt::ApplicationActive) {
                trace("foreground");
                if (sessionStatus == "offline" && online())
                    retrySessions();
                scan();
                if (!path.isEmpty())
                    settle.start();
            }
        });
    QTimer::singleShot(0, this, [this] { if (!generation) restore(); });
}

bool ProgressSync::logging() const
{
    return !db->flag("sync-log-disabled");
}

void ProgressSync::setLogging(bool on)
{
    db->setFlag("sync-log-disabled", !on);
    trace("logging-on");
    emit changed();
}

// Wake diagnostics also include bounded, escaped task names. Never log book paths or response bodies.
void ProgressSync::trace(const QString &event) const
{
    if (!logging())
        return;
    QFile file(FLASHDIR "/pbookorbit-sync.log");
    if (QFileInfo(file).isSymLink())
        return;
    const auto line = QString("%1 book=%2 file=%3 %4\n")
        .arg(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs))
        .arg(bookId).arg(fileId).arg(event).toUtf8();
    if (file.open(QIODevice::WriteOnly | (file.size() + line.size() > 256 * 1024
                                          ? QIODevice::Truncate : QIODevice::Append)))
        file.write(line);
}

void ProgressSync::reject(const QString &code, const QString &message)
{
    trace("reject=" + code);
    reason = message;
    finish("unsupported");
}

QVariantList ProgressSync::books() const
{
    QVariantList result;
    if (!enabled || owner != account())
        return result;
    const auto *selected = preview ? preview : this;
    int linked = 0;
    for (const auto &item : db->syncFiles(owner)) {
        auto row = item.toMap();
        const auto file = row.value("path").toString();
        if (!QFileInfo(file).isFile())
            continue;
        const bool known = row.value("fileId").toInt() > 0;
        linked += known;
        const bool current = selected->path == file;
        row.insert("selected", current);
        row.insert("status", !known ? "unlinked" : current ? selected->status : outcomes.value(file, "ready"));
        if (row.value("title").toString().isEmpty())
            row.insert("title", QFileInfo(file).completeBaseName());
        result.append(row);
    }
    const auto recorded = db->allBookFiles();
    auto files = observed.keys();
    files.sort(Qt::CaseInsensitive);
    for (const auto &file : files) {
        if (!recorded.contains(file) && QFileInfo(file).isFile())
            result.append(QVariantMap{{"bookId", -1}, {"path", file}, {"selected", false},
                          {"title", QFileInfo(file).completeBaseName()}, {"status", "unmatched"}});
    }
    trace(QString("list total=%1 linked=%2").arg(result.size()).arg(linked));
    return result;
}

void ProgressSync::clearPreview()
{
    delete preview;
    preview = nullptr;
}

void ProgressSync::refreshDisplay()
{
    if (preview) {
        if (preview->fileId <= 0) {
            const auto file = preview->path;
            inspect(file);
        } else {
            preview->check();
        }
        return;
    }
    const int run = generation;
    scan();
    if (run == generation && !path.isEmpty())
        check();
}

void ProgressSync::inspect(const QString &file)
{
    if (file.isEmpty() && preview && (!preview->busy || preview->readOnly)) {
        clearPreview();
        emit changed();
        return;
    }
    if (!enabled || owner != account() || busy || (preview && preview->busy))
        return;
    for (const auto &item : books()) {
        const auto row = item.toMap();
        if (row.value("path") != file || row.value("bookId").toInt() <= 0)
            continue;
        clearPreview();
        preview = new ProgressSync(this, session, db, account, true);
        auto *view = preview;
        view->enabled = view->inspecting = view->readOnly = true;
        view->owner = owner;
        view->read = read;
        const int id = row.value("bookId").toInt();
        connect(view, &ProgressSync::changed, this, [this, view, id, file] {
            if (!view->busy && view->fileId > 0) {
                outcomes.insert(file, view->status);
                if (!view->readOnly && view->status == "pending" && view->saved.contains("opening"))
                    QTimer::singleShot(0, view, [this, id, file] { opened(id, file); });
            }
            emit changed();
        });
        if (row.value("fileId").toInt() > 0) {
            view->select(id, file);
            return;
        }
        view->bookId = id;
        view->path = file;
        view->title = row.value("title").toString();
        view->busy = true;
        view->status = "checking";
        view->trace("link-start");
        emit changed();
        auto *link = new EpubLink(view, session, db);
        connect(link, &EpubLink::finished, view, [view, id, file](const QString &code) {
            view->trace("link=" + code);
            if (code == "linked")
                view->select(id, file);
            else if (code == "offline")
                view->finish("offline");
            else
                view->reject(code, code == "size" ? tr("This EPUB exceeds the 16 MiB limit.")
                    : tr("Cannot verify this copy against BookOrbit. Download the matching EPUB. (%1)").arg(code));
        });
        link->start(id, file, owner);
        return;
    }
}

void ProgressSync::scan()
{
    if (!enabled || queued || owner != account())
        return;
    QString issue;
    const auto current = library(&issue);
    if (!scanned || issue != scanIssue || current != observed)
        trace(QString("library entries=%1 issue=%2").arg(current.size()).arg(issue.isEmpty() ? "none" : issue));
    scanIssue = issue;
    scanned = true;
    if (!issue.isEmpty()) {
        if (path.isEmpty() && reason != readerdevice::issueMessage(issue)) {
            reason = readerdevice::issueMessage(issue);
            emit changed();
        }
        return;
    }
    if (path.isEmpty() && !reason.isEmpty()) {
        reason.clear();
        emit changed();
    }
    if (current != observed) {
        // The firmware can open and close a book between two task samples.
        // Its saved position and open time still change in the library.
        int updated = 0, unlinked = 0;
        for (auto it = current.cbegin(); it != current.cend(); ++it)
            if (!it.value().isEmpty() && it.value() != observed.value(it.key()))
                ++updated;
        for (const auto &item : db->syncFiles(owner)) {
            const auto row = item.toMap();
            const auto file = row.value("path").toString();
            if (current.value(file).isEmpty() || current.value(file) == observed.value(file))
                continue;
            if (row.value("fileId").toInt() <= 0) {
                ++unlinked;
                continue;
            }
            if (file == path && fileId > 0) {
                if (observed.contains(file))
                    settle.start();
                continue;
            }
            external.insert(file, row.value("bookId").toInt());
        }
        const bool listChanged = observed.keys() != current.keys();
        observed = current;
        if (listChanged)
            emit changed();
        trace(QString("library changed=%1 unlinked=%2 queued=%3").arg(updated).arg(unlinked).arg(external.size()));
    }
    nextExternal();
}

void ProgressSync::nextExternal()
{
    if (!enabled || queued || busy || !launchDir.isEmpty() || worker || (preview && preview->busy) || settle.isActive() || external.isEmpty())
        return;
    // A library rescan must not move observation away from the active reader.
    if (last.active && last.reader)
        return;
    const auto file = external.firstKey();
    const int id = external.take(file);
    if ((file != path || fileId <= 0) && db->epubFileId(id, file, owner) > 0 && QFileInfo(file).isFile()) {
        if (preview && preview->path == file)
            clearPreview();
        trace(QString("external-open-or-change book=%1").arg(id));
        select(id, file);
    }
}

void ProgressSync::reset()
{
    clearWakeCheck();
    releaseLaunch();
    wakeStep = {};
    wakeDialog = wakePending = false;
    lastWakeTarget.clear();
    jumpFrom.clear();
    jumpTo.clear();
    ++generation;
    resetSessions();
    scanner.stop();
    observed.clear();
    external.clear();
    outcomes.clear();
    scanned = false;
    scanIssue.clear();
    clearPreview();
    bookId = fileId = -1;
    reason.clear();
    timer.stop();
    settle.stop();
    busy = repeat = enabled = connected = false;
    owner.clear();
    path.clear();
    title.clear();
    profile.clear();
    backlog.clear();
    delete worker;
    worker = nullptr;
    local = remote = {};
    last = {};
    previous = {};
    saved.clear();
    status = "off";
    emit changed();
}

void ProgressSync::enable(bool value)
{
    const auto key = account();
    if (key.isEmpty() || enabled == value)
        return;
    db->setFlag(setting(key), value);
    if (!value) {
        enableSessions(false);
        trace("disabled");
        reset();
        return;
    }
    restore();
}

void ProgressSync::startBackground(const QString &file)
{
    initialFile = file;
    restore();
    initialFile.clear();
}

void ProgressSync::handOver()
{
    if (enabled && sessionsEnabled && timer.isActive()) {
        auto leaving = read(path);
        leaving.active = false;
        measure(leaving);
    }
    trace("background-handover");
}

void ProgressSync::restore()
{
    reset();
    owner = account();
    if (owner.isEmpty() || !db->flag(setting(owner)))
        return;
    enabled = true;
    restoreSessions();
    trace("enabled");
    scanner.start();
    QTimer::singleShot(0, this, &ProgressSync::scan);
    if (!initialFile.isEmpty()) {
        trace("background-start");
        for (const auto &entry : db->syncFiles(owner)) {
            const auto row = entry.toMap();
            const int id = row.value("bookId").toInt();
            if (row.value("path").toString() == initialFile && db->epubFileId(id, initialFile, owner) > 0) {
                select(id, initialFile);
                return;
            }
        }
        // Keep watching for verified books. The handler also opens unrelated EPUBs.
        finish("idle");
        return;
    }
    const auto recent = db->list(setting(owner) + "/target");
    if (recent.size() == 2 && db->epubFileId(recent.first().toInt(), recent.last(), owner) > 0
            && QFileInfo(recent.last()).isFile()) {
        select(recent.first().toInt(), recent.last());
        return;
    }
    const auto target = db->readerTarget(owner, space);
    if (target.isEmpty()) {
        finish("idle");
        return;
    }
    select(target.value("bookId").toInt(), target.value("path").toString());
}

void ProgressSync::removed(const QString &file)
{
    if (sessionsEnabled)
        retrySessions();
    external.remove(file);
    outcomes.remove(file);
    if (preview && preview->path == file)
        clearPreview();
    if (worker && worker->path == file) {
        delete worker;
        worker = nullptr;
    }
    if (enabled && path == file)
        restore();
}

void ProgressSync::opened(int id, const QString &file)
{
    if (!enabled || !file.endsWith(".epub", Qt::CaseInsensitive))
        return;
    if (worker && worker->path == file) {
        delete worker;
        worker = nullptr;
    }
    clearPreview();
    external.remove(file);
    trace(QString("app-open book=%1").arg(id));
    backlog.clear();
    if (path == file && id == bookId && fileId > 0) {
        check();
        return;
    }
    select(id, file);
}

void ProgressSync::select(int id, const QString &file)
{
    clearWakeCheck();
    wakeStep = {};
    wakePending = wakeDialog = false;
    lastWakeTarget.clear();
    // A second book can be opened before the next three-second task sample.
    if (sessionsEnabled && !path.isEmpty() && path != file && last.active) {
        auto leaving = read(path);
        leaving.active = false;
        measure(leaving);
    }
    if (path != file) {
        releaseLaunch();
        jumpFrom.clear();
        jumpTo.clear();
    }
    ++generation;
    settle.stop();
    timer.stop();
    busy = repeat = false;
    reason.clear();
    reading = {};
    readingProfile.clear();
    path = file;
    bookId = id;
    fileId = db->epubFileId(id, file, owner);
    title = db->bookDetails(id).value("title").toString();
    if (title.isEmpty())
        title = QFileInfo(path).completeBaseName();
    local = remote = {};
    previous = {};
    saved.clear();
    last = {};
    profile.clear();
    trace(inspecting ? "inspect" : queued ? "retry" : "track");
    if (fileId <= 0 || !QFileInfo(path).isFile()) {
        reject("source", tr("No verified download for this account. Select the EPUB in the list to verify it."));
        return;
    }
    progressPath = QString("/books/files/%1/progress").arg(fileId);
    if (!queued) {
        db->setList(setting(owner) + "/target", {QString::number(id), file});
        timer.start();
    }
    check();
}

bool ProgressSync::online() const
{
    return session->online() && session->networkConnected();
}

bool ProgressSync::valid(int id) const
{
    return enabled && generation == id && owner == account() && fileId > 0
        && db->epubFileId(bookId, path, owner) == fileId;
}

bool ProgressSync::unchanged() const
{
    const auto now = read(path);
    return now.profile == profile && now.position == rawPosition && bookFileHash(path) == hash;
}

bool ProgressSync::canUpload() const
{
    return enabled && !busy && choice(status) && !local.cfi.isEmpty()
        && (emptyProgress(previous) || advances(local, remote));
}

bool ProgressSync::canOpen() const
{
    return enabled && !busy && choice(status) && !last.reader && !remote.cfi.isEmpty();
}

void ProgressSync::clearWakeCheck()
{
    ++checkId;
    wakeCheckUntil = -1;
    cancelledWake = false;
    afterCheck = {};
    if (auto dismiss = std::exchange(dismissCheck, {}))
        dismiss();
}

void ProgressSync::beginWakeCheck()
{
    if (!showWakeCheck || dismissCheck || wakeStep || wakeDialog || confirming || queued)
        return;
    const int id = ++checkId;
    trace("wake-check=start");
    QElapsedTimer started;
    started.start();
    const auto dismiss = showWakeCheck(path, [this, id](bool cancelled) {
        if (id != checkId)
            return;
        ++checkId;
        dismissCheck = {};
        auto resume = std::exchange(afterCheck, {});
        if (cancelled) {
            // Discard only this comparison. Session may be shared with
            // downloads, so do not abort the connection or sign out.
            trace("wake-check=cancelled");
            ++generation;
            cancelledWake = true;
            wakePending = repeat = false;
            settle.stop();
            finish("pending");
        } else if (resume) {
            trace("wake-check=complete");
            resume();
        }
    });
    if (!dismiss)
        return;

    // InkView takes focus and draws asynchronously. A fast GET can finish
    // before the dialog appears. A reset still dismisses it immediately.
    dismissCheck = [this, id, started, dismiss] {
        const int remaining = 1200 - int(started.elapsed());
        if (id != checkId || remaining <= 0) {
            dismiss();
            return;
        }
        QTimer::singleShot(remaining, this, [this, id, dismiss] {
            if (id == checkId && dismissCheck)
                dismiss();
        });
    };
}

void ProgressSync::observe()
{
    auto row = read(path);
    // The temporary InkView task covers the reader. Its own focus
    // transitions are neither a task switch nor a new wake event.
    if (dismissCheck && row.reader && row.profile == profile)
        row.active = last.active;
    if (!dismissCheck)
        measure(row);
    const bool wake = last.suspendMs >= 0 && row.suspendMs - last.suspendMs > 500;
    const bool left = (last.active && !row.active) || (last.reader && !row.reader);
    const bool changedPosition = row.position != last.position || row.profile != last.profile;
    if (wake || changedPosition || row.reader != last.reader)
        cancelledWake = false;
    const bool retry = !cancelledWake && !connected && online() && status != "unsupported";
    const bool task = row.reader != last.reader;
    const bool wasActive = last.active;
    const bool returning = last.reader && row.reader && row.active && !wasActive;
    // A failed handoff can leave the same task active without another
    // foreground event. Ask once on the next active sample, never in a loop.
    const bool retryChoice = row.reader && row.active && saved.contains("wakeRetry")
        && lastWakeTarget.isEmpty() && !busy && !wakeDialog && launchDir.isEmpty() && online();
    if (!row.reader || row.profile != last.profile) {
        if (dismissCheck) {
            clearWakeCheck();
            ++generation;
            busy = repeat = false;
        }
        wakePending = false;
    } else if (!wakeDialog && launchDir.isEmpty() && (retryChoice || wake || returning || (retry && row.active))) {
        if (!wakePending || wake || returning)
            wakeRetries = wakeSkipSamples = 0;
        wakePending = true;
        if (wake)
            lastWakeTarget.clear();
    }

    // Allow one more three-second sample for the reader to regain focus.
    if (!wakePending || retryChoice || wakeDialog || dismissCheck || !launchDir.isEmpty())
        wakeCheckUntil = -1;
    else if (wake)
        wakeCheckUntil = row.awakeMs + 5000;

    const auto oldIssue = last.issue;
    const auto priorProfile = last.profile;
    last = row;
    if (!online())
        connected = false;
    if (preview && !preview->busy && preview->path == path && (changedPosition || left || task || wake)) {
        clearPreview();
        emit changed();
    }
    if (sessionsEnabled && sessionCount && (retry || wake || row.profile != priorProfile) && online())
        retrySessions();
    const bool resumed = row.active && !wasActive;
    // Wi-Fi may report connected before BookOrbit is reachable. A request
    // without an HTTP response leaves Session offline, so check() alone
    // cannot recover. Retry on the existing 3 s samples even if a failed
    // refresh did not emit onlineChanged. Never replay a dialog choice.
    const bool retryWake = wakePending && row.reader && row.active && !wakeDialog
        && launchDir.isEmpty() && !busy && wakeRetries < 3 && valid(generation);
    if ((wake || resumed || retryWake) && !session->online() && session->networkConnected()
            && !session->refreshing() && !session->busy()) {
        if (wake || resumed) {
            session->checkServer();
        } else if (wakeSkipSamples > 0) {
            --wakeSkipSamples;
        } else {
            ++wakeRetries;
            wakeSkipSamples = (1 << wakeRetries) - 1;
            trace(QString("wake-reconnect attempt=%1").arg(wakeRetries));
            session->checkServer();
        }
    }
    if (retryChoice || retry || wake || resumed || left || changedPosition || task || row.issue != oldIssue) {
        trace(QString("observe left=%1 reconnect=%2 wake=%3 positionChanged=%4 taskChanged=%5")
            .arg(left).arg(retry).arg(wake).arg(changedPosition).arg(task));
        if (retryChoice || left || retry || wake || resumed)
            check();
        else
            settle.start();
    }

    // The reader can still be in the background on the first sample after sleep.
    if (wake && (row.reader || sessionCount > 0) && !session->networkConnected()
            && !cancelledWake && !wakeDialog && launchDir.isEmpty() && valid(generation)) {
        const int run = generation;
        QPointer<ProgressSync> self(this);
        trace("wake-wifi=request");
        session->whenNetwork([self, run](bool ready) {
            if (!self || !self->valid(run) || self->cancelledWake)
                return;
            self->trace(ready ? "wake-wifi=connected" : "wake-wifi=offline");
            if (!ready || !self->session->networkConnected())
                return;
            if (!self->session->online()) {
                if (!self->session->refreshing() && !self->session->busy())
                    self->session->checkServer();
                return;
            }

            if (!self->connected)
                self->check();
            if (self->sessionsEnabled && self->sessionCount)
                self->retrySessions();
        });
    }
}

ProgressSync::Hold ProgressSync::sessionHold(const QString &file, const QString &userProfile) const
{
    const auto state = db->readerCheck(file, space, userProfile);
    const auto result = state.value("status").toString();
    if (state.value("sessionConflict").toBool() || result == "conflict" || result == "unbased")
        return Hold::Conflict;
    // The firmware can save a position just before its delayed comparison.
    // Wait for that comparison, including on restart or after a failed POST.
    if ((file == path && userProfile == profile && (busy || settle.isActive()))
            || state.contains("opening") || (result == "pending" && !state.contains("jumpFrom")))
        return Hold::Comparing;
    return Hold::None;
}

bool ProgressSync::save(const QString &outcome)
{
    if (readOnly)
        return true;
    // A recheck writes "pending" before it knows the outcome. Keep a
    // separate hold through offline/error paths and process restarts.
    if (outcome == "conflict" || outcome == "unbased")
        saved.insert("sessionConflict", true);
    else if (outcome == "same" || outcome == "sent") {
        saved.remove("sessionConflict");
        saved.remove("wakeRetry");
    }
    saved.insert("status", outcome);
    if (!local.cfi.isEmpty())
        saved.insert("local", local.cfi);
    return db->saveReaderCheck(path, space, profile, saved);
}

void ProgressSync::finish(const QString &outcome)
{
    if (dismissCheck && outcome != "offline" && !repeat) {
        afterCheck = [this, outcome] { finish(outcome); };
        dismissCheck();
        return;
    }
    wakeStep = {};
    busy = false;
    status = outcome;
    trace("result=" + outcome);
    if (outcome == "same" || outcome == "sent")
        lastWakeTarget.clear();
    if (!launchDir.isEmpty() && !choosing)
        decideLaunch(outcome);
    else if (wakePending && !wakeDialog && launchDir.isEmpty() && !repeat)
        decideWake(outcome);
    // A manual choice in a preview or a backlog comparison can resolve
    // a conflict for a book other than the one currently observed.
    auto *sender = queued ? qobject_cast<ProgressSync *>(parent()) : this;
    if (sender && !readOnly && sender->sessionsEnabled && sender->sessionCount
            && (sender->sessionStatus == "queued" || sender->sessionStatus == "conflict"))
        QTimer::singleShot(0, sender, &ProgressSync::flushSessions);
    if (!path.isEmpty())
        outcomes.insert(path, outcome);
    if (outcome == "error" && reason.isEmpty())
        reason = tr("Could not save or confirm the position.");
    if (!queued && !external.isEmpty())
        QTimer::singleShot(0, this, &ProgressSync::nextExternal);
    emit changed();
    if (queued)
        return;
    if (repeat) {
        repeat = false;
        settle.start();
    } else {
        drain();
    }
}

// Pending uploads must never replace the book being observed on the device.
void ProgressSync::drain()
{
    if (queued || worker || !enabled || !online())
        return;
    while (!backlog.isEmpty()) {
        const auto next = backlog.takeFirst().toMap();
        const auto file = next.value("path").toString();
        if (file == path || db->readerCheck(file, space, profile).value("status") != "pending"
                || read(file).profile != profile)
            continue;
        worker = new ProgressSync(this, session, db, account, true);
        worker->enabled = true;
        worker->owner = owner;
        worker->read = read;
        connect(worker, &ProgressSync::changed, this, [this] {
            if (worker && !worker->busy) {
                outcomes.insert(worker->path, worker->status);
                worker->deleteLater();
                worker = nullptr;
                emit changed();
                QTimer::singleShot(0, this, &ProgressSync::drain);
            }
        });
        worker->select(next.value("bookId").toInt(), file);
        return;
    }
}

void ProgressSync::resolve(const QString &cfi, std::function<void(readerbook::Location)> done)
{
    const int run = generation;
    const auto file = path;
    const auto expected = downloadSha;
    if (QFileInfo(file).size() > 16 * 1024 * 1024) {
        reject("size", tr("This EPUB exceeds the 16 MiB limit."));
        return;
    }
    if (expected.isEmpty()) {
        reject("missing-sha", tr("The download checksum is missing. Download the EPUB again."));
        return;
    }
    auto result = std::make_shared<readerbook::Location>();
    auto verified = std::make_shared<bool>(false);
    auto *thread = QThread::create([file, cfi, result, verified, expected] {
        QFile epub(file);
        QCryptographicHash digest(QCryptographicHash::Sha256);
        if (expected.isEmpty() || epub.size() > 16 * 1024 * 1024 || !epub.open(QIODevice::ReadOnly)
                || !digest.addData(&epub) || QString::fromLatin1(digest.result().toHex()) != expected)
            return;
        *verified = true;
        if (!cfi.isEmpty())
            *result = readerbook::locate(file, cfi);
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    connect(thread, &QThread::finished, this, [this, run, done, result, verified] {
        if (!valid(run))
            return;
        if (!*verified || db->readerCheck(path, "download", "source").value("sha256").toString() != downloadSha) {
            if (!confirming)
                save("unsupported");
            reject("sha", tr("The file is unreadable or has changed since download."));
            return;
        }
        if (!unchanged()) {
            repeat = true;
            finish("pending");
            return;
        }
        done(*result);
    });
    thread->start();
}

void ProgressSync::fail(const QString &stage, int code)
{
    trace(QString("failure=%1 code=%2").arg(stage).arg(code));
    reason = tr("BookOrbit request failed (%1, code %2).").arg(stage).arg(code);
    finish(online() ? "error" : "offline");
}

void ProgressSync::check(Action action)
{
    if (!enabled || path.isEmpty())
        return;
    if (afterCheck)
        return;
    if (busy || choosing || wakeDialog) {
        repeat = true;
        return;
    }
    if (action == Open && !canOpen())
        return;
    if (action == Upload && (!choice(status) || local.cfi.isEmpty()))
        return;
    readOnly = inspecting && action == Compare;
    reason.clear();
    trace(readOnly ? "preview" : action == Compare ? "compare" : action == Open ? "open-server" : "confirm-upload");
    settle.stop();
    const int run = ++generation;
    if (!valid(run) || !QFileInfo(path).isFile()) {
        timer.stop();
        reject("source", tr("No verified download for this account. Select the EPUB in the list to verify it."));
        return;
    }
    auto row = read(path);
    if (dismissCheck && row.reader && row.profile == profile)
        row.active = last.active;
    if (wakeCheckUntil >= 0) {
        if (!row.reader || row.profile != profile || row.awakeMs > wakeCheckUntil
                || !wakePending || cancelledWake || action != Compare || !launchDir.isEmpty()) {
            wakeCheckUntil = -1;
        } else if (row.active) {
            wakeCheckUntil = -1;
            beginWakeCheck();
        }
    }
    if (action != Compare && (row.profile != profile || row.position != rawPosition || !unchanged())) {
        finish("unknown");
        settle.start();
        return;
    }
    if (row.profile != profile) {
        jumpFrom.clear();
        jumpTo.clear();
        // A newly started tracker may still see the pre-launch position.
        // Restore the baseline before counting the first active sample.
        if (sessionsEnabled && !queued && !row.profile.isEmpty() && !row.position.isEmpty()) {
            const auto state = db->readerCheck(path, space, row.profile);
            if (state.value("jumpFrom") == row.position)
                jumpTo = state.value("base").toString();
            else if (state.value("local") == row.position)
                jumpTo = state.value("opening").toString();
            if (ReaderTime::textPosition(jumpTo))
                jumpFrom = row.position;
            else
                jumpTo.clear();
        }
        previous = {};
        local = remote = {};
    }
    last = row;
    profile = row.profile;
    if (!dismissCheck)
        measure(row);
    rawPosition = row.position;
    if (logging() && !queued)
        trace("epub-handler=" + readerdevice::handlerStatus(path));
    trace(QString("device reader=%1 active=%2 position=%3").arg(row.reader).arg(row.active).arg(!rawPosition.isEmpty()));
    if (profile.isEmpty()) {
        local = remote = {};
        reject(row.issue.isEmpty() ? QString("device") : row.issue, readerdevice::issueMessage(row.issue));
        return;
    }
    hash = bookFileHash(path);
    saved = db->readerCheck(path, space, profile);
    // Preserve an unresolved conflict before marking pending.
    if (saved.value("status") == "conflict" || saved.value("status") == "unbased")
        saved.insert("sessionConflict", true);
    if (hash.isEmpty() || (!saved.value("hash").toString().isEmpty() && saved.value("hash") != hash)) {
        reject("fingerprint", tr("The file is unreadable or has changed since download."));
        return;
    }
    saved.insert("hash", hash);
    // Keep the native value for race checks. While it still reports the
    // old page, compare and display the accepted target for this edition.
    if (saved.contains("jumpFrom") && !rawPosition.isEmpty()
            && saved.value("jumpFrom") != rawPosition && ReaderTime::textPosition(rawPosition))
        saved.remove("jumpFrom");
    const bool provisional = !rawPosition.isEmpty() && saved.value("jumpFrom") == rawPosition
        && ReaderTime::textPosition(saved.value("base").toString());
    local = {};
    if (!rawPosition.isEmpty())
        saved.insert("local", rawPosition);
    if (!save("pending")) {
        finish("error");
        return;
    }
    connected = online();
    if (!connected) {
        trace(QString("offline session=%1 network=%2").arg(session->online()).arg(session->networkConnected()));
        finish("offline");
        return;
    }
    if (!queued && !worker && backlog.isEmpty()) {
        for (const auto &entry : db->pendingReaders(owner, space))
            if (entry.toMap().value("path") != path)
                backlog.append(entry);
    }
    busy = true;
    status = "checking";
    emit changed();
    downloadSha = db->readerCheck(path, "download", "source").value("sha256").toString();
    if (provisional)
        trace("jump-baseline=active");
    resolve(provisional ? saved.value("base").toString() : rawPosition, [this, action](readerbook::Location here) {
        local = here;
        if (!rawPosition.isEmpty() && local.cfi.isEmpty()) {
            save("unsupported");
            reject("local-cfi", tr("Cannot locate the saved position in this EPUB."));
            return;
        }
        details(action);
    });
}

void ProgressSync::details(Action action)
{
    const int run = generation;
    QPointer<ProgressSync> self(this);
    trace("get-details");
    session->request("GET", QString("/books/%1").arg(bookId), {}, [self, run, action](const QByteArray &data) {
        if (!self || !self->valid(run))
            return;
        const auto files = QJsonDocument::fromJson(data).object().value("files").toArray();
        for (const auto &item : files) {
            const auto file = item.toObject();
            if (file.value("id").toInt() == self->fileId && file.value("fileHash").toString() == self->hash) {
                self->verifiedRun = run;
                self->fetch(false, action);
                return;
            }
        }
        self->reject("edition", tr("BookOrbit returned a different file or checksum."));
    }, [self, run](int code, const QString &) { if (self && self->valid(run)) self->fail("details", code); });
}

void ProgressSync::fetch(bool confirm, Action action)
{
    QPointer<ProgressSync> self(this);
    const int run = generation;
    trace(confirm ? "get-confirmation" : "get-progress");
    session->request("GET", progressPath, {}, [self, run, action, confirm](const QByteArray &bytes) {
        if (!self || !self->valid(run))
            return;
        const auto reply = QJsonDocument::fromJson(bytes).object();
        if (reply.isEmpty()) {
            self->fail("response");
            return;
        }
        if (!self->unchanged()) {
            self->repeat = true;
            self->finish("pending");
            return;
        }
        if (!confirm && self->confirming) {
            // Reuse the two resolved locations only for the exact response
            // that prompted this launch. Recheck the full EPUB digest without
            // parsing the spine again. resolve also checks generation, account,
            // file association, active profile and native position on return.
            if (reply != self->previous || !self->online() || !QFileInfo(self->launchDir).isDir()) {
                self->trace("launch-stale");
                self->finish(self->saved.value("status", "pending").toString());
                return;
            }
            self->resolve({}, [self, action](readerbook::Location) {
                if (!self->online() || !QFileInfo(self->launchDir).isDir()) {
                    self->finish(self->saved.value("status", "pending").toString());
                    return;
                }
                if (action == Open)
                    self->sendPosition();
                else if (action == Upload && !self->local.cfi.isEmpty())
                    self->post();
                else
                    self->finish("pending");
            });
            return;
        }
        const auto cfi = reply.value("cfi").toString();
        const auto resolved = [self, action, confirm, reply, cfi](const readerbook::Location &there) {
            if (!there.issue.isEmpty())
                self->trace("server-cfi=" + there.issue);
            else if (!there.rangeEnd.isEmpty())
                self->trace("server-range=verified");
            else if (cfi.contains('['))
                self->trace("server-ids=verified");

            if (!confirm) {
                self->remote = there;
                self->compare(action, reply);
                return;
            }
            if (there.cfi.isEmpty() || there.cfi != self->local.cfi
                    || qAbs(reply.value("percentage").toDouble(-1) - self->local.percentage) > 0.01) {
                self->trace("confirmation-mismatch");
                self->finish("error");
                return;
            }
            self->previous = reply;
            self->remote = self->local;
            self->saved.insert("base", self->local.cfi);
            self->finish(self->save("sent") ? "sent" : "error");
        };
        if (cfi == self->local.cfi)
            resolved(self->local);
        else
            self->resolve(cfi, resolved);
    }, [self, run](int code, const QString &) { if (self && self->valid(run)) self->fail("progress", code); });
}

void ProgressSync::compare(Action action, const QJsonObject &reply)
{
    if (dismissCheck && action == Compare) {
        // Return focus before offering a choice or starting a write.
        const int run = generation;
        afterCheck = [this, run, reply] {
            if (!valid(run))
                return;
            if (!unchanged() || !read(path).active) {
                wakePending = false;
                repeat = true;
                finish("pending");
                return;
            }
            compare(Compare, reply);
        };
        dismissCheck();
        return;
    }
    const bool confirmed = previous == reply;
    previous = reply;
    const bool empty = emptyProgress(reply);
    const double percent = reply.value("percentage").toDouble(-1);
    if (percent >= 0 && percent <= 100)
        remote.percentage = percent;
    if (!empty && (remote.cfi.isEmpty() || percent < 0 || percent > 100)) {
        reason = tr("The server position cannot be mapped to this EPUB.");
        finish(save("unknown") ? "unknown" : "error");
        return;
    }
    if (!empty)
        saved.insert("knownRemote", true);
    const auto base = saved.value("base").toString();
    if (!local.cfi.isEmpty() && local.cfi == remote.cfi) {
        saved.insert("base", local.cfi);
        saved.remove("opening");
        // On a real launch the native reader still needs the target CFI.
        if (saved.contains("jumpFrom") && !launchDir.isEmpty()) {
            saved.remove("sessionConflict");
            finish(save("server") ? "server" : "error");
            return;
        }
        finish(save("same") ? "same" : "error");
        return;
    }
    if (action == WakeUpload) {
        const auto now = read(path);
        if (!confirmed || !now.reader || !now.active || !online() || !unchanged()) {
            trace("wake-stale");
            repeat = true;
            finish("pending");
            return;
        }
    }
    if (action == Open && !read(path).reader
            && confirmed && !remote.cfi.isEmpty() && unchanged()) {
        saved.insert("opening", remote.cfi);
        if (!save("pending")) {
            finish("error");
            return;
        }
#if defined(EMULATOR) && !defined(PBOOKORBIT_TESTS)
        finish("unsupported");
#else
        const auto position = "pbr:/webkit?##" + remote.cfi.toUtf8();
        const char *args[] = {"-force_read_position", position.constData(), nullptr};
        const int rc = OpenBook2(path.toUtf8().constData(), 2, args, OB_ADDTOLAST | OB_WITHRETURN);
        if (rc > 0)
            sessionJump(rawPosition, remote.cfi);
        if (rc < 0) {
            saved.remove("opening");
            save("error");
        }
        finish(rc < 0 ? "error" : "pending");
#endif
        return;
    }
    if (action == Compare && saved.contains("wakeRetry") && !empty) {
        finish(save("conflict") ? "conflict" : "error");
        return;
    }
    // A provisional location is never evidence for an automatic POST.
    // A new server position still reaches the normal choice flow.
    if (saved.contains("jumpFrom") && !saved.contains("opening")
            && !(confirmed && (action == Upload || action == WakeUpload))) {
        const QString result = empty ? "unknown" : "server";
        finish(save(result) ? result : QString("error"));
        return;
    }
    const bool pending = saved.contains("opening");
    const bool fresh = empty && base.isEmpty() && !saved.contains("knownRemote");
    const bool onlyLocal = !base.isEmpty() && base == remote.cfi;
    if (readOnly && !pending && !local.cfi.isEmpty() && (fresh || onlyLocal)) {
        finish(fresh || advances(local, remote) ? "local" : "server");
        return;
    }
    if (local.cfi.isEmpty() && empty)
        reason = tr("No saved position yet. Close the book in the PocketBook reader and check again.");
    if (!local.cfi.isEmpty() && (((action == Upload || action == WakeUpload) && confirmed)
            || (action == Compare && !pending && (fresh || onlyLocal)))) {
        post();
        return;
    }
    const QString result = pending ? "pending" : local.cfi.isEmpty() ? (empty ? "unknown" : "server")
        : base.isEmpty() ? "unbased" : base == local.cfi ? "server" : "conflict";
    finish(save(result) ? result : QString("error"));
}

void ProgressSync::post()
{
    // All write paths, including explicit InkPad choices, pass this check.
    // Only the first upload to a verified empty server has no baseline.
    if (!emptyProgress(previous) && !advances(local, remote)) {
        trace("post-blocked=not-ahead");
        releaseLaunch();
        finish(save("server") ? "server" : "error");
        return;
    }
    if (!online() || !unchanged()) {
        releaseLaunch();
        finish("pending");
        return;
    }
    saved.remove("opening");
    saved.remove("wakeRetry");
    // A verified local choice does not have to wait for POST and readback.
    releaseLaunch();
    trace("post-progress");
    status = "sending";
    emit changed();
    QPointer<ProgressSync> self(this);
    const int run = generation;
    local.percentage = uploadPercent(local.percentage);
    const QJsonObject body{{"cfi", local.cfi}, {"percentage", local.percentage}};
    session->guardedRequest("POST", progressPath, QJsonDocument(body), [self, run](const QByteArray &) {
        if (self && self->valid(run))
            self->fetch(true, Compare);
    }, [self, run](int code, const QString &) { if (self && self->valid(run)) self->fail("upload", code); },
    [self, run] { return self && self->valid(run) && self->unchanged() && self->online(); });
}
