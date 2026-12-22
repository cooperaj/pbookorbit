#pragma once

#include "core/readerbook.h"
#include "core/readerdevice.h"
#include "core/readertime.h"
#include <QJsonObject>
#include <QTimer>
#include <QSet>
#include <QMap>
#include <QVariantMap>
#include <functional>

class Database;
class Session;

// Account-scoped production sync. Wake reopening requires an explicit BookOrbit choice.
class ProgressSync : public QObject
{
    Q_OBJECT
public:
    enum Action { Compare, Upload, Open, WakeUpload };
    using WakeStep = std::function<QString(const QString &, const std::function<bool()> &)>;
    using Answer = std::function<void(int, WakeStep)>;
    std::function<void(const QString &, const QByteArray &, Answer)> promptWake;
    using Dismiss = std::function<void()>;
    std::function<Dismiss(const QString &, std::function<void(bool)>)> showWakeCheck;
    ProgressSync(QObject *parent, Session *session, Database *db, std::function<QString()> account, bool queued = false);
    void reportWakeDialog(bool requested, bool focused, bool visible, bool expired, bool lost, bool ok,
                          const QString &handoff, const QString &page) const;
    void startBackground(const QString &file);
    void handOver();
    void requestOpen(const QString &file, const QString &directory);

    void enable(bool value);
    void enableSessions(bool value);
    void retrySessions();
    bool sessionsEnabled = false;
    QString sessionStatus = "idle";
    int sessionCount = 0, sessionSeconds = 0;
    void opened(int id, const QString &file);
    void removed(const QString &file);
    void check(Action action = Compare);
    bool canOpen() const;
    bool canUpload() const;

    void inspect(const QString &file);
    void refreshDisplay();
    ProgressSync *display() { return preview ? preview : this; }
    QVariantList books() const;
    bool logging() const;
    void setLogging(bool on);
    void scan();
#ifdef PBOOKORBIT_TESTS
    void sampleForTest() { if (enabled && timer.isActive()) observe(); }
#endif
    std::function<QHash<QString, QString>(QString *)> library = readerdevice::libraryPositions;
    QString reason;
    bool enabled = false;
    QString status = "off", title;
    readerbook::Location local, remote;
    std::function<readerdevice::Snapshot(const QString &)> read = readerdevice::readEpub;

signals:
    void changed();
    void sessionsChanged();

private:
    void reset();
    void beginWakeCheck();
    void clearWakeCheck();
    Dismiss dismissCheck;
    std::function<void()> afterCheck;
    int checkId = 0;
    qint64 wakeCheckUntil = -1;
    bool cancelledWake = false;
    WakeStep wakeStep;
    void continueWake(int run, const QString &target, bool first);
    void decideWake(const QString &outcome);
    bool wakePending = false, wakeDialog = false;
    int wakeRetries = 0, wakeSkipSamples = 0;
    QString lastWakeTarget;
    void decideLaunch(const QString &outcome);
    void releaseLaunch();
    void awaitChoice(const QString &dir, int attempts, std::function<void(int)> decide);
    void sendPosition();
    void rememberJump(const QString &from, const QString &target);
    void awaitReceipt(const QString &directory, int run, int attempts);
    QString launchDir;
    bool choosing = false, confirming = false;
    QString jumpFrom, jumpTo;
    void restore();
    QString initialFile;
    void observe();
    void measure(const readerdevice::Snapshot &row);
    ReaderTime reading;
    QString readingProfile;
    void resetSessions();
    void restoreSessions();
    void flushSessions();
    enum class Hold { None, Comparing, Conflict };
    Hold sessionHold(const QString &file, const QString &userProfile) const;
    bool discardWaiting(const QString &file, const QString &userProfile);
    void sessionJump(const QString &from, const QString &to);
    void settlePositions(const QString &file, const readerdevice::Snapshot &row);
    QSet<QString> waitingFiles;
    QHash<QString, qint64> closedSince;
    void sessionResult(const QString &result);
    void processSession(const QVariantMap &entry);
    void setSessionStatus(const QString &value);
    QString sendingSession;
    QSet<QString> skippedSessions;
    QTimer sessionRetry;
    int sessionRun = 0, verifiedRun = -1;
    void drain();
    void resolve(const QString &cfi, std::function<void(readerbook::Location)> done);
    void details(Action action);
    void select(int id, const QString &file);
    void finish(const QString &outcome);
    bool valid(int id) const;
    bool unchanged() const;
    bool online() const;
    bool save(const QString &outcome);
    void compare(Action action, const QJsonObject &reply);
    void post();
    void fetch(bool confirm, Action action);
    void fail(const QString &stage, int code = 0);
    void trace(const QString &event) const;
    void reject(const QString &code, const QString &message);
    void nextExternal();
    void clearPreview();
    ProgressSync *preview = nullptr;
    bool inspecting = false, readOnly = false;
    QTimer scanner;
    QHash<QString, QString> observed, outcomes;
    QMap<QString, int> external;
    QString scanIssue;
    bool scanned = false;

    Session *session;
    Database *db;
    std::function<QString()> account;
    QString owner, path, hash, downloadSha, profile, progressPath, rawPosition;
    int bookId = -1, fileId = -1, generation = 0;
    bool busy = false, repeat = false, connected = false;
    readerdevice::Snapshot last;
    QTimer timer, settle;
    QVariantMap saved;
    QJsonObject previous;
    QVariantList backlog;
    const bool queued;
    ProgressSync *worker = nullptr;
};
