#include "core/progresssync.h"
#include "core/bookfinder.h"
#include "core/database.h"
#include "core/session.h"

#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QSaveFile>

namespace {
bool publish(const QString &dir, const QString &name, const QByteArray &line)
{
    const QFileInfo info(dir);
    if (dir.isEmpty() || !info.isDir() || info.canonicalFilePath() != dir
            || QFileInfo::exists(dir + "/result"))
        return false;
    QSaveFile file(dir + "/" + name);
    return file.open(QIODevice::WriteOnly) && file.write(line) == line.size() && file.commit();
}
}

void ProgressSync::releaseLaunch()
{
    if (!launchDir.isEmpty())
        publish(launchDir, "result", "local\n");
    launchDir.clear();
    choosing = confirming = false;
}

void ProgressSync::requestOpen(const QString &file, const QString &directory)
{
    if (!enabled || queued || wakeDialog || dismissCheck || wakeStep || !launchDir.isEmpty() || owner != account()) {
        publish(directory, "result", "local\n");
        return;
    }
    for (const auto &item : db->syncFiles(owner)) {
        const auto row = item.toMap();
        const int id = row.value("bookId").toInt();
        if (row.value("path") != file || db->epubFileId(id, file, owner) <= 0)
            continue;
        trace("launch-check");
        // Join the initial comparison on cold start. A running owner also
        // handles later opens without a second Session or token refresh.
        if (file != path || id != bookId || fileId <= 0)
            opened(id, file);
        if (path != file || !timer.isActive() || !session->networkConnected())
            break;
        wakePending = false;
        launchDir = directory;
        if (!session->online()) {
            // Wi-Fi has returned after a failed request. The headless owner
            // has no touch events to wake Session. onlineChanged retries.
            connected = false;
            if (!session->refreshing() && !session->busy())
                session->goOnline();
            QTimer::singleShot(4500, this, [this, directory] {
                if (launchDir == directory && !choosing && !confirming)
                    releaseLaunch();
            });
            return;
        }
        if (!busy)
            check();
        return;
    }
    publish(directory, "result", "local\n");
}

void ProgressSync::decideLaunch(const QString &outcome)
{
    const auto dir = launchDir;
    if (confirming || !QFileInfo(dir).isDir() || !valid(generation)
            || !ReaderTime::textPosition(remote.cfi) || !unchanged()) {
        releaseLaunch();
        return;
    }
    const int run = generation;
    QPointer<ProgressSync> self(this);
    const bool deferred = outcome == "server" && saved.value("sessionConflict").toBool();
    const bool automatic = outcome == "server" && !deferred && (!saved.contains("opening") || local.cfi.isEmpty());
    auto decide = [self, run, dir, automatic](int button) {
        if (!self || self->launchDir != dir)
            return;
        self->choosing = false;
        if (!self->valid(run) || !self->unchanged() || !QFileInfo(dir).isDir()
                || !self->online() || (button != 1 && button != 2)) {
            self->releaseLaunch();
            return;
        }
        // Keep the verified CFIs and the saved conflict until the reader
        // acknowledges the jump or the upload has been read back. A user
        // decision can take seconds, so check the server edition again too.
        self->confirming = self->busy = true;
        self->status = "checking";
        self->trace(button == 1 ? "launch-local" : "launch-server");
        if (automatic)
            self->fetch(false, Open);
        else
            self->details(button == 1 ? Upload : Open);
    };
    if (automatic) {
        choosing = true;
        QTimer::singleShot(0, this, [decide] { decide(2); });
        return;
    }
    const auto percentages = QByteArray::number(local.percentage, 'f', 2) + ' '
        + QByteArray::number(remote.percentage, 'f', 2) + '\n';
    if ((deferred || outcome == "conflict" || outcome == "unbased" || (outcome == "pending" && saved.contains("opening")))
            && !local.cfi.isEmpty() && publish(dir, "choosing", percentages)) {
        trace("launch-choice");
        choosing = true;
        awaitChoice(dir, 200, decide);
        return;
    }
    releaseLaunch();
}

void ProgressSync::awaitChoice(const QString &dir, int attempts, std::function<void(int)> decide)
{
    if (!choosing || launchDir != dir)
        return;
    const auto file = dir + "/choice";
    const QFileInfo info(file);
    if (!info.exists() && attempts > 0 && QFileInfo(dir).isDir()) {
        QTimer::singleShot(100, this, [this, dir, attempts, decide] { awaitChoice(dir, attempts - 1, decide); });
        return;
    }
    QFile input(file);
    if (!info.isFile() || info.isSymLink() || !input.open(QIODevice::ReadOnly)) {
        trace("choice-missing");
        decide(0);
        return;
    }
    const auto value = input.read(3);
    const int button = value == "1\n" ? 1 : value == "2\n" ? 2 : 0;
    trace(button == 1 ? "choice-local" : button == 2 ? "choice-server" : "choice-deferred");
    decide(button);
}

void ProgressSync::sendPosition()
{
    // Do not advance the baseline until the handler has accepted the CFI.
    // A timeout or an offline launch leaves the old baseline intact.
    if (!ReaderTime::textPosition(remote.cfi) || !online()
            || !publish(launchDir, "result", "pbr:/webkit?##" + remote.cfi.toUtf8() + '\n')) {
        releaseLaunch();
        finish(saved.value("status", "server").toString());
        return;
    }
    // The shell cannot acknowledge until InkView has released the screen.
    // Poll in the background only, stopping as soon as the mailbox is gone.
    awaitReceipt(launchDir, generation, QFileInfo::exists(launchDir + "/choice") ? 400 : 30);
}

void ProgressSync::awaitReceipt(const QString &dir, int run, int attempts)
{
    if (!valid(run) || launchDir != dir)
        return;
    if (!QFileInfo::exists(dir + "/accepted")) {
        if (attempts && QFileInfo(dir).isDir()) {
            QTimer::singleShot(50, this, [this, dir, run, attempts] { awaitReceipt(dir, run, attempts - 1); });
            return;
        }
        trace("launch-no-receipt");
        releaseLaunch();
        finish(saved.value("status", "server").toString());
        return;
    }
    for (const auto &name : {"/accepted", "/choosing", "/visible", "/choice", "/result"})
        QFile::remove(dir + name);
    QDir().rmdir(dir);
    releaseLaunch();
    sessionJump(rawPosition, remote.cfi);
    if (!unchanged()) {
        repeat = true;
        finish("pending");
        return;
    }
    trace("launch-accepted");
    rememberJump(rawPosition, remote.cfi);
}

void ProgressSync::rememberJump(const QString &from, const QString &target)
{
    saved.remove("opening");
    saved.remove("wakeRetry");
    saved.remove("sessionConflict");
    saved.insert("base", target);
    if (from != target && ReaderTime::textPosition(from))
        saved.insert("jumpFrom", from);
    else
        saved.remove("jumpFrom");
    local = remote;
    finish(save("pending") ? "pending" : "error");
}

void ProgressSync::reportWakeDialog(bool requested, bool focused, bool visible, bool expired, bool lost, bool ok,
                          const QString &handoff, const QString &page) const
{
    trace(QString("wake-dialog requested=%1 focused=%2 dialogCalled=%3 expired=%4 lost=%5 ok=%6 handoff=%7 page=%8")
          .arg(requested).arg(focused).arg(visible).arg(expired).arg(lost).arg(ok).arg(handoff).arg(page));
}

void ProgressSync::continueWake(int run, const QString &target, bool first)
{
    if (generation != run || !wakeStep || !busy)
        return;
    const auto current = [this, run, first] {
        if (!valid(run) || hash.isEmpty() || bookFileHash(path) != hash)
            return false;
        // A regular close can save a new native position. Require the old
        // position only before closing, and keep checking the same profile.
        const auto row = read(path);
        return row.profile == profile && (!first || (row.active && row.reader
            && row.position == rawPosition));
    };
    if (!valid(run) || !ReaderTime::textPosition(target) || saved.value("opening") != target) {
        trace("wake-service=cancel");
        finish("pending");
        return;
    }
    const auto result = wakeStep(target, current);
    if (!result.isEmpty()) {
        trace("wake-service=" + result);
        // A failed close or open must not leave the persistent "opening"
        // lock in place. Keep uploads on hold until the conflict is resolved.
        // WakeReader emits these results only after verifying the book in the foreground.
        if (!result.endsWith(" open=foreground")) {
            saved.remove("opening");
            saved.insert("wakeRetry", true);
            lastWakeTarget.clear();
            wakePending = repeat = false;
            settle.stop();
            trace("wake-retry=armed");
            finish(save("conflict") ? "conflict" : "error");
            return;
        }
        // Closing the old task can have saved a different page. Remember
        // that post-close value only after the new book task is foreground.
        const auto row = read(path);
        if (!valid(run) || row.profile != profile || bookFileHash(path) != hash
                || !ReaderTime::textPosition(row.position)) {
            trace("wake-baseline=unverified");
            finish("pending");
            return;
        }
        rawPosition = row.position;
        sessionJump(rawPosition, target);
        trace("wake-baseline=accepted");
        rememberJump(rawPosition, target);
        return;
    }
    if (first)
        trace("wake-service=close-requested reader-active=1");
    QTimer::singleShot(first ? 500 : 150, this, [this, run, target] { continueWake(run, target, false); });
}

void ProgressSync::decideWake(const QString &outcome)
{
    if (!promptWake || !online() || !valid(generation) || queued)
        return;
    const auto now = read(path);
    if (!now.active || !now.reader || !unchanged())
        return;
    wakePending = false;
    // A reader may accept the open request yet keep its old page. Give
    // firmware a chance to save it until the next wake, then allow a new
    // choice if the stored CFI still differs. Never infer success from rc.
    const bool unresolved = outcome == "pending" && saved.contains("opening")
        && saved.value("sessionConflict").toBool() && lastWakeTarget.isEmpty();
    if ((!unresolved && outcome != "server" && outcome != "conflict" && outcome != "unbased")
            || (saved.contains("opening") && !unresolved)
            || !ReaderTime::textPosition(remote.cfi) || local.cfi.isEmpty()
            || remote.cfi == lastWakeTarget)
        return;

    // Even a server-only change is undecided while the old page is visible.
    // Keep the hold across dialog cancellation, offline retries and restarts.
    saved.insert("sessionConflict", true);
    if (!save(outcome))
        return;
    lastWakeTarget = remote.cfi;
    wakeDialog = true;
    trace("wake-choice");
    const int run = generation;
    QPointer<ProgressSync> self(this);
    const auto values = QByteArray::number(local.percentage, 'f', 2) + ' '
        + QByteArray::number(remote.percentage, 'f', 2) + '\n';
    promptWake(path, values, [self, run, target = remote.cfi](int button, WakeStep step) {
        if (!self || !self->wakeDialog || self->generation != run)
            return;
        self->wakeDialog = false;
        const auto row = self->read(self->path);
        if (!self->valid(run) || !row.reader || !row.active || (button == 1 && !self->online())
                || !self->unchanged() || (button != 1 && (button != 2 || !step))) {
            self->trace("wake-deferred");
            self->repeat = false;
            self->settle.start();
            return;
        }
        self->repeat = false;
        if (button == 1) {
            self->trace("wake-local");
            self->check(WakeUpload);
            return;
        }

        // BookOrbit means the position shown in this dialog. Recheck the
        // local EPUB digest only, without fetching or mapping a new CFI.
        self->settle.stop();
        self->wakeStep = std::move(step);
        self->busy = true;
        self->status = "checking";
        self->trace("wake-server source=dialog");
        const int openingRun = ++self->generation;
        self->resolve({}, [self, openingRun, target](readerbook::Location) {
            if (!self || !self->valid(openingRun) || !self->wakeStep)
                return;
            const auto now = self->read(self->path);
            if (!now.active || !now.reader || !self->unchanged()) {
                self->trace("wake-stale");
                self->finish("pending");
                return;
            }
            self->saved.remove("wakeRetry");
            self->saved.insert("opening", target);
            if (!self->save("pending")) {
                self->saved.remove("opening");
                self->finish("error");
                return;
            }
            self->continueWake(openingRun, target, true);
        });
    });
}
