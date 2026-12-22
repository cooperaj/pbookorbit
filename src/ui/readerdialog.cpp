#include "ui/readerdialog.h"

#include "core/epubmailbox.h"
#include "core/translator.h"
#include <inkview.h>
#include <QCoreApplication>
#include <QFile>
#include <QSaveFile>
#include <cstring>
#include <unistd.h>

namespace {

// InkView can terminate with _exit(0) inside CloseApp. Publish the choice
// while the foreground task still owns the screen, before leaving InkView.
QString dialogDir;
QByteArray message, later;
// Only a wake prompt has a live reader task to return to. EVT_SHOW alone
// also arrives for background InkView tasks on this firmware.
int readerTask = -1, readerSub = -1;
bool focused = false, requested = false, finished = false;
int readerPid = -1;
bool pageCopied = false, checking = false;

void markWake(const QString &name)
{
    QFile marker(dialogDir + '/' + name);
    marker.open(QIODevice::WriteOnly | QIODevice::NewOnly);
}

bool ownsScreen()
{
    int task = -1, sub = -1;
    GetActiveTask(&task, &sub);
    return task >= 0 && task == GetCurrentTask() && IsTaskActive();
}

void answerConflict(int button)
{
    if (finished)
        return;
    finished = true;
    const bool restore = readerTask >= 0 && focused && ownsScreen();
    if (readerTask >= 0 && !restore)
        button = 3;
    QSaveFile choice(dialogDir + "/choice");
    const QByteArray value = button == 1 ? "1\n" : button == 2 ? "2\n" : "3\n";
    const bool saved = choice.open(QIODevice::WriteOnly) && choice.write(value) == value.size()
        && choice.commit();
    if (restore) {
        const auto *info = GetTaskInfo(readerTask);
        if (readerPid > 0 && info && info->task == readerTask && info->mainpid == readerPid
                && ownsScreen()) {
            if (saved)
                markWake("returned");
            SetActiveTask(readerTask, readerSub);
        }
    }
    CloseApp();
}

void expireConflict()
{
    if (finished)
        return;
    if (readerTask >= 0)
        markWake("expired");
    answerConflict(3);
}

// CopyTaskFb can move the content to compensate for a different panel
// height. Preserve the reader's exact layout when the canvases match.
// The reader surface is borrowed read-only and never written to disk.
bool copyReaderPage()
{
    auto *dst = GetCanvas();
    if (!dst || !dst->addr || dst->width <= 0 || dst->width > 4096
            || dst->height <= 0 || dst->height > 4096 || (dst->depth != 8 && dst->depth != 24))
        return false;
    auto *source = GetTaskFramebuffer(readerTask);
    if (!source)
        return false;
    const auto *src = source;
    const int bytes = dst->width * (dst->depth / 8);
    const bool grayToColor = src->depth == 8 && dst->depth == 24;
    const bool match = src->addr && src->width == dst->width && src->height == dst->height
        && (src->depth == dst->depth || grayToColor)
        && src->scanline >= (grayToColor ? dst->width : bytes) && dst->scanline >= bytes
        && src->scanline <= 65536 && dst->scanline <= 65536;
    if (match && src->addr != dst->addr) {
        for (int y = 0; y < dst->height; ++y) {
            const auto *from = src->addr + y * src->scanline;
            auto *to = dst->addr + y * dst->scanline;
            if (grayToColor) {
                for (int x = 0; x < dst->width; ++x)
                    to[3*x] = to[3*x + 1] = to[3*x + 2] = from[x];
            } else {
                std::memcpy(to, from, bytes);
            }
        }
    }
    ReleaseTaskFramebuffer(source);
    return match;
}

void pollWakeCheck()
{
    if (finished)
        return;
    if (!ownsScreen() || !QFileInfo::exists(dialogDir)
            || QFileInfo::exists(dialogDir + "/checked")) {
        answerConflict(3);
        return;
    }
    SetHardTimer("pbo-check-result", pollWakeCheck, 150);
}

void cancelWakeCheck(int)
{
    if (!finished && ownsScreen())
        markWake("cancelled");
    answerConflict(3);
}

void showConflict()
{
    if (finished)
        return;
    if (readerTask >= 0) {
        const auto *reader = GetTaskInfo(readerTask);
        if (reader && reader->task == readerTask)
            readerPid = reader->mainpid;
        if (!ownsScreen() || GetDialogShow()) {
            markWake("blocked");
            answerConflict(3);
            return;
        }
        if (copyReaderPage()) {
            markWake("page-exact");
        } else if (!pageCopied) {
            // Already foreground at startup. CopyActiveFb would read our
            // own surface, so ask InkView to convert the reader's format.
            CopyTaskFb(readerTask);
            markWake("page-task");
        }
        if (!ownsScreen() || finished)
            return answerConflict(3);
    }
    if (checking && QFileInfo::exists(dialogDir + "/checked"))
        return answerConflict(3);
    QFile marker(dialogDir + "/visible");
    if (!marker.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        CloseApp();
        return;
    }
    marker.close();
    alarm(0);
    SetHardTimer("pbo-choice-expire", expireConflict, 15000);
    if (checking) {
        Dialog(ICON_INFORMATION, "PBookOrbit", message.constData(), later.constData(), nullptr, cancelWakeCheck);
        pollWakeCheck();
        return;
    }
    Dialog3(ICON_QUESTION, "PBookOrbit", message.constData(), "InkPad", "BookOrbit", later.constData(), answerConflict);
}

void prepareConflict()
{
    Translator translator(QString::fromUtf8(currentLang()));
    QCoreApplication::installTranslator(&translator);
    checking = readerTask >= 0 && QFileInfo::exists(dialogDir + "/checking");
    if (checking) {
        message = QCoreApplication::translate("EpubLaunch", "Checking reading progress on BookOrbit…").toUtf8();
        later = QCoreApplication::translate("EpubLaunch", "Cancel").toUtf8();
        SetHardTimer("pbo-show-choice", showConflict, 300);
        return;
    }
    QFile input(dialogDir + "/choosing");
    if (QFileInfo(input).isSymLink() || !input.open(QIODevice::ReadOnly)) {
        CloseApp();
        return;
    }
    const auto values = input.read(64).trimmed().split(' ');
    if (values.size() != 2) {
        CloseApp();
        return;
    }
    const auto percent = [](const QByteArray &v) { return QString::number(v.toDouble(), 'f', 2); };
    message = QCoreApplication::translate("EpubLaunch",
        "The positions differ. Which one should be kept?\nInkPad %1%\nBookOrbit %2%")
        .arg(percent(values[0]), percent(values[1])).toUtf8();
    later = QCoreApplication::translate("EpubLaunch", "Decide later").toUtf8();
    // Let the first screen layout settle before installing touch targets.
    if (readerTask < 0) {
        ClearScreen();
        FullUpdate();
    }
    SetHardTimer("pbo-show-choice", showConflict, 300);
}

// Give the reader's framebuffer to the temporary task before requesting
// focus. Never steal focus if the user has already switched elsewhere.
void focusWake()
{
    if (finished || focused)
        return;
    if (QFileInfo::exists(dialogDir + "/checked") && !ownsScreen())
        return answerConflict(3);
    const int self = GetCurrentTask();
    if (self < 0 || self == readerTask)
        return answerConflict(3);
    if (ownsScreen()) {
        focused = true;
        markWake("focused");
        prepareConflict();
        return;
    }
    int task = -1, sub = -1;
    GetActiveTask(&task, &sub);
    if (task != readerTask || sub != readerSub || requested)
        return answerConflict(3);
    CopyActiveFb();
    pageCopied = true;
    markWake("page-active");
    GetActiveTask(&task, &sub);
    if (task != readerTask || sub != readerSub)
        return answerConflict(3);
    requested = true;
    markWake("requested");
    SetActiveTask(self, CURRENTSUBTASK);
    // Some releases deliver EVT_FOREGROUND synchronously, others later.
    if (!focused)
        SetHardTimer("pbo-verify-focus", focusWake, 600);
}

int conflictEvent(int type, int, int)
{
    static bool shown = false;
    if (readerTask >= 0) {
        if (type == EVT_INIT)
            SetHardTimer("pbo-request-focus", focusWake, 100);
        else if (type == EVT_FOREGROUND && !focused && ownsScreen())
            focusWake();
        else if (type == EVT_BACKGROUND && focused && !finished) {
            markWake("lost");
            focused = false;
            if (!finished)
                answerConflict(3);
        }
    } else if (type == EVT_SHOW && !shown) {
        shown = true;
        prepareConflict();
    }
    return 0;
}

}

int runReaderDialog(int argc, char **argv)
{
    const bool wakeChoice = argc == 5;
    if (wakeChoice) {
        bool validTask = false, validSub = false;
        readerTask = QString::fromUtf8(argv[3]).toInt(&validTask);
        readerSub = QString::fromUtf8(argv[4]).toInt(&validSub);
        if (!validTask || !validSub || readerTask < 0 || readerSub < 0)
            return 1;
    }
    QCoreApplication app(argc, argv);
    dialogDir = epubMailbox(QString::fromUtf8(argv[2]));
    if (dialogDir.isEmpty())
        return 1;
    // An invisible task must not block opening for the whole choice interval.
    alarm(5);
    if (wakeChoice) {
        // InkView registers tasks and routes CopyActiveFb by process
        // group. QProcess may inherit the Qt window's group. Give only
        // the wake helper its own surface before any InkView call.
        if (getpgrp() != getpid() && setpgid(0, 0) != 0) {
            markWake("group-failed");
            return 1;
        }
        InitInkview(TASK_BACKGROUND | TASK_COPYLASTFB | TASK_FB_RGB24);
    }
    InkViewMain(conflictEvent);
    return 0;
}
