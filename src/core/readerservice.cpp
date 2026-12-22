#include "core/readerservice.h"

#include "core/database.h"
#include "core/epubmailbox.h"
#include "core/progresssync.h"
#include "core/readerinstance.h"
#include "core/session.h"
#include "core/wakereader.h"
#include <inkview.h>
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QSaveFile>
#include <QTemporaryDir>
#include <memory>

namespace readerservice {
namespace {
const QString endpoint = "/tmp/pbookorbit.socket";

void localFallback(const QString &request)
{
    const auto dir = epubMailbox(request);
    if (dir.isEmpty() || QFileInfo::exists(dir + "/result"))
        return;
    QSaveFile file(dir + "/result");
    if (file.open(QIODevice::WriteOnly) && file.write("local\n") == 6)
        file.commit();
}

}

// A second handler must use the existing owner's Session, even if the
// ordinary app window is open. No credentials or CFIs cross this socket.
void forwardLaunch(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto book = QString::fromUtf8(argv[2]);
    const auto dir = QString::fromUtf8(argv[3]);
    if (epubMailbox(dir).isEmpty())
        return;
    QLocalSocket socket;
    socket.connectToServer(endpoint);
    const auto request = QJsonDocument(QJsonObject{{"path", book}, {"dir", dir}})
                             .toJson(QJsonDocument::Compact) + '\n';
    if (!socket.waitForConnected(500) || socket.write(request) != request.size()
            || (socket.bytesToWrite() && !socket.waitForBytesWritten(500)))
        localFallback(dir);
}

void listenForBooks(ProgressSync *sync)
{
    const auto launch = [sync](const QString &book, const QByteArray &values, ProgressSync::Answer answer,
                               const std::shared_ptr<QTemporaryDir> &dir) {
        int task = -1, sub = -1, active = -1, activeSub = -1;
        if (FindTaskByBook(book.toUtf8().constData(), &task, &sub) != 1)
            return answer(3, {});
        GetActiveTask(&active, &activeSub);
        if (task < 0 || task != active || sub != activeSub || task == GetCurrentTask())
            return answer(3, {});
        const auto *info = GetTaskInfo(task);
        if (!info || info->task != task || info->mainpid <= 0)
            return answer(3, {});
        auto reader = std::make_shared<WakeReader>(task, sub, info->mainpid, book.toStdString());
        if (!dir->isValid() || epubMailbox(dir->path()).isEmpty())
            return answer(3, {});
        QFile input(dir->filePath(values.isEmpty() ? "checking" : "choosing"));
        if (!input.open(QIODevice::WriteOnly | QIODevice::NewOnly)
                || input.write(values) != values.size() || !input.flush())
            return answer(3, {});
        input.close();
        // Reuse the standalone foreground InkView dialog. The sync owner
        // keeps its network session and never takes over the reader task.
        auto *child = new QProcess(sync);
        auto done = [child, sync, dir, answer, reader](bool ok) {
            child->deleteLater();
            const auto has = [&](const char *name) { return QFile::exists(dir->filePath(name)); };
            QFile choice(dir->filePath("choice"));
            const auto code = ok && has("visible") && has("returned") && !has("lost")
                && !QFileInfo(choice).isSymLink() && choice.open(QIODevice::ReadOnly)
                ? choice.read(3) : QByteArray();
            const int button = code == "1\n" ? 1 : code == "2\n" ? 2 : 3;
            const QString result = has("returned") ? "return-requested" : "none";
            const QString page = has("page-exact") ? "exact" : has("page-active") ? "active"
                : has("page-task") ? "task"
                : has("group-failed") ? "group-failed" : "none";
            sync->reportWakeDialog(has("requested"), has("focused"), has("visible"),
                                   has("expired"), has("lost"), ok, result, page);
            if (has("checking")) {
                const bool cancelled = has("cancelled") || has("lost") || has("expired");
                QTimer::singleShot(has("returned") ? 350 : 0, sync, [answer, cancelled] {
                    answer(cancelled ? 1 : 3, {});
                });
                return;
            }
            // The helper has exited. Never take focus from another app.
            QTimer::singleShot(350, sync, [answer, button, reader] {
                if (button == 3 || !reader->focused())
                    return answer(3, {});
                if (button == 1)
                    return answer(1, {});
                answer(2, [reader](const QString &cfi, const std::function<bool()> &current) {
                    return QString::fromStdString(reader->step(cfi.toStdString(), current));
                });
            });
        };
        QObject::connect(child, &QProcess::finished, sync, [done](int code, QProcess::ExitStatus exit) {
            done(exit == QProcess::NormalExit && code != 137 && code != 142);
        });
        QObject::connect(child, &QProcess::errorOccurred, sync, [done](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
                done(false);
        });
        child->start("/bin/busybox", {"timeout", "-t", "36", "-s", "KILL",
                     "/mnt/ext1/applications/pbookorbit/pbookorbit", "--wake-choice", dir->path(),
                     QString::number(task), QString::number(sub)});
    };
    sync->promptWake = [launch](const QString &book, const QByteArray &values, ProgressSync::Answer answer) {
        launch(book, values, answer, std::make_shared<QTemporaryDir>("/tmp/pbo-epub-XXXXXX"));
    };
    sync->showWakeCheck = [launch, sync](const QString &book, std::function<void(bool)> done) {
        auto dir = std::make_shared<QTemporaryDir>("/tmp/pbo-epub-XXXXXX");
        launch(book, {}, [sync, done](int button, ProgressSync::WakeStep) {
            // Startup failures can be synchronous. Always let the owner
            // finish installing its dismissal callback first.
            QTimer::singleShot(0, sync, [done, button] { done(button == 1); });
        }, dir);
        return [dir] {
            if (dir->isValid()) {
                QFile marker(dir->filePath("checked"));
                marker.open(QIODevice::WriteOnly | QIODevice::NewOnly);
            }
        };
    };
    auto *server = new QLocalServer(sync);
    server->setSocketOptions(QLocalServer::UserAccessOption);
    // Only the process holding ReaderInstance's exclusive lock can listen.
    QLocalServer::removeServer(endpoint);
    QObject::connect(server, &QLocalServer::newConnection, sync, [server, sync] {
        while (auto *peer = server->nextPendingConnection()) {
            peer->setReadBufferSize(8192);
            QTimer::singleShot(1500, peer, &QObject::deleteLater);
            auto receive = [sync, peer] {
                if (!peer->canReadLine())
                    return;
                const auto obj = QJsonDocument::fromJson(peer->readLine()).object();
                const auto dir = epubMailbox(obj.value("dir").toString());
                peer->deleteLater();
                if (!dir.isEmpty())
                    sync->requestOpen(obj.value("path").toString(), dir);
            };
            QObject::connect(peer, &QLocalSocket::readyRead, peer, receive);
            receive();
        }
    });
    server->listen(endpoint);
}

int startBackground(int argc, char **argv, const ReaderInstance &instance)
{
    InitInkview(TASK_NOHANDLER);
    QCoreApplication app(argc, argv);
    Database database(qEnvironmentVariable("PBOOKORBIT_DB", QString::fromUtf8(CONFIGPATH "/pbookorbit.db")));
    Session session(&database);
    const QString dir = argc == 4 ? QString::fromUtf8(argv[3]) : QString();
    if (!session.signedIn()) {
        localFallback(dir);
        return 0;
    }
    ProgressSync sync(nullptr, &session, &database, [&session] { return session.downloadAccount(); });
    listenForBooks(&sync);
    const auto book = QString::fromUtf8(argv[2]);
    sync.startBackground(book);
    const auto reply = epubMailbox(dir);
    if (!reply.isEmpty())
        sync.requestOpen(book, reply);
    if (!sync.enabled)
        return 0;

    QTimer handover;
    QObject::connect(&handover, &QTimer::timeout, &app, [&] {
        if (!session.refreshing() && (!sync.enabled || instance.windowRequested())) {
            sync.handOver();
            app.quit();
        }
    });
    handover.start(1000);
    return app.exec();
}

}
