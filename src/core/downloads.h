#pragma once

#include "core/readerdevice.h"
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QVariantMap>

#include <functional>

class ProgressSync;
class Session;
class Database;
class QNetworkReply;
class QTimer;

// Downloads books to the device and opens them in the system reader.
//
// Ebooks go to /mnt/ext1/Books and audiobooks to Audio Books, under the server's file name.
// Where a book has several formats, the primary file is used. An audiobook BookOrbit keeps
// as several tracks (one file each) downloads whole, into a folder of its own under Audio
// Books: "Audio Books/<title>/<track>". Each download's path and list
// entry are saved in the database, so a book counts as downloaded while its file exists,
// and downloaded books can be listed without the server.
//
// One download at a time. It streams to a hidden ".part" file that's renamed when complete,
// so the system library never sees a partial book. A book's tracks download one after
// another, and the book is recorded only once all of them are there.
class Downloads : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList syncBooks READ syncBooks NOTIFY syncBooksChanged)
    Q_PROPERTY(QString syncReason READ syncReason NOTIFY syncChanged)
    Q_PROPERTY(bool syncLogging READ syncLogging WRITE setSyncLogging NOTIFY syncChanged)
    Q_PROPERTY(bool syncSessions READ syncSessions WRITE setSyncSessions NOTIFY sessionSyncChanged)
    Q_PROPERTY(QString syncSessionStatus READ syncSessionStatus NOTIFY sessionSyncChanged)
    Q_PROPERTY(int syncSessionCount READ syncSessionCount NOTIFY sessionSyncChanged)
    Q_PROPERTY(int syncSessionSeconds READ syncSessionSeconds NOTIFY sessionSyncChanged)
    Q_PROPERTY(bool syncEnabled READ syncEnabled WRITE setSyncEnabled NOTIFY syncChanged)
    Q_PROPERTY(QString syncStatus READ syncStatus NOTIFY syncChanged)
    Q_PROPERTY(QString syncTitle READ syncTitle NOTIFY syncChanged)
    Q_PROPERTY(QString syncLocal READ syncLocal NOTIFY syncChanged)
    Q_PROPERTY(QString syncRemote READ syncRemote NOTIFY syncChanged)
    Q_PROPERTY(double syncLocalPercent READ syncLocalPercent NOTIFY syncChanged)
    Q_PROPERTY(double syncRemotePercent READ syncRemotePercent NOTIFY syncChanged)
    Q_PROPERTY(bool syncCanUpload READ syncCanUpload NOTIFY syncChanged)
    Q_PROPERTY(bool syncCanOpenServer READ syncCanOpenServer NOTIFY syncChanged)
    // The book downloading now, or -1
    Q_PROPERTY(int bookId READ bookId NOTIFY changed)
    // Progress, 0-100, in whole percent so the screen redraws rarely
    Q_PROPERTY(int percent READ percent NOTIFY changed)
    // Why the last download failed, or ""
    Q_PROPERTY(QString error READ error NOTIFY changed)
    // Bumped when a book arrives, so QML re-checks isOnDevice()
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    // freeSpace gives the bytes free on the device's storage; the real figure by default
    Downloads(Session *session, Database *database, std::function<qint64()> freeSpace = {},
              QObject *parent = nullptr);

    QVariantList syncBooks() const;
    QString syncReason() const;
    Q_INVOKABLE QString epubStartupStatus() const;
    Q_INVOKABLE QString setEpubStartup(bool enabled);
    bool syncLogging() const;
    void setSyncLogging(bool enabled);
    Q_INVOKABLE void syncSelect(const QString &path);
    bool syncSessions() const;
    void setSyncSessions(bool enabled);
    QString syncSessionStatus() const;
    int syncSessionCount() const;
    int syncSessionSeconds() const;
    Q_INVOKABLE void syncRetrySessions();
    bool syncEnabled() const;
    QString syncStatus() const;
    QString syncTitle() const;
    QString syncLocal() const;
    QString syncRemote() const;
    double syncLocalPercent() const;
    double syncRemotePercent() const;
    bool syncCanUpload() const;
    bool syncCanOpenServer() const;
    void setSyncEnabled(bool enabled);
    Q_INVOKABLE void syncNow();
    Q_INVOKABLE void syncUseLocal();
    Q_INVOKABLE void syncUseServer();
#ifdef PBOOKORBIT_TESTS
    void sampleReaderForTest();
    void scanForTest(const QHash<QString, QString> &positions);
    void setReaderDeviceForTest(std::function<readerdevice::Snapshot(const QString &)> device);
#endif
    int bookId() const { return m_bookId; }
    int percent() const { return m_percent; }
    QString error() const { return m_error; }
    int revision() const { return m_revision; }

    Q_INVOKABLE bool isOnDevice(int bookId) const;
    // Formats of a book's files on the device, e.g. ["epub"]
    Q_INVOKABLE QStringList formatsOnDevice(int bookId) const;
    // Kinds of a book's files on the device: "ebook", "audiobook" or both
    Q_INVOKABLE QStringList kindsOnDevice(int bookId) const;
    // "ebook" or "audiobook", for a format such as "epub"
    Q_INVOKABLE QString kindOf(const QString &format) const;
    // The formats of a kind, "ebook" or "audiobook" (see formats.h)
    Q_INVOKABLE QStringList formatsOf(const QString &kind) const;
    // Downloaded books' list entries as saved at download time, plus downloadedFormats
    Q_INVOKABLE QVariantList downloadedBooks() const;
    // The file a download would fetch, {id, format, sizeBytes, folder, tracks} where folder
    // is "Books" or "Audio Books". The primary file, or fileId's. For an audiobook,
    // sizeBytes counts all its tracks and tracks is how many there are. Empty if none.
    Q_INVOKABLE QVariantMap fileToDownload(const QVariantMap &book, int fileId = -1) const;
    // Bytes free on the device's storage, where Books and Audio Books are
    Q_INVOKABLE qint64 freeSpace() const { return m_freeSpace(); }
    // Downloads the primary file, or fileId's. Emits downloaded(bookId), or sets error.
    Q_INVOKABLE void download(const QVariantMap &book, int fileId = -1);
    Q_INVOKABLE void cancel();
    // Opens a downloaded book: ebooks in the reader, audiobooks in the audiobook app. The
    // ebook if both are on the device, unless kind ("ebook" or "audiobook") says which. An
    // audiobook in several tracks the player doesn't have yet is given to it first, and
    // plays once it has them all (see playWhenAdded()).
    Q_INVOKABLE bool open(int bookId, const QString &kind = QString());
    // Apps that can open this format, as the system's Open with menu lists them, e.g.
    // [{app: "koreader.app", name: "KOReader"}]. Read from the firmware's and
    // /mnt/ext1/system/config's extensions.cfg (KOReader registers itself in the latter).
    Q_INVOKABLE QVariantList appsFor(const QString &format) const;
    // Opens the book's file in app (from appsFor()) and saves that choice in handlers.cfg,
    // like the system's Open with, so the system library uses it too
    Q_INVOKABLE bool openWith(int bookId, const QString &format, const QString &app);
    // The book's files on the device
    Q_INVOKABLE QStringList pathsOnDevice(int bookId) const;
    // Deletes the book's files and forgets them: all of them, or with kind ("ebook" or
    // "audiobook") only those. Returns false if a file couldn't be deleted (it stays
    // recorded).
    Q_INVOKABLE bool remove(int bookId, const QString &kind = QString());

    // The source of a downloaded EPUB for this account, or -1 if unknown
    int epubFileId(int bookId, const QString &path) const;
    // Every recorded book file, whether or not it still exists
    QSet<QString> recordedPaths() const;
    // A book file found on the device, and the book it matched
    struct Existing {
        int bookId;
        QString path;
        QVariantMap entry;   // the book's list entry
    };
    // Records them as though the app had downloaded them
    void addExisting(const QList<Existing> &books);
    // Bumps revision, for saved entries updated elsewhere
    void entriesChanged();

signals:
    void syncBooksChanged();
    void syncChanged();
    void sessionSyncChanged();
    void changed();
    void downloaded(int bookId);

private:
    // Asks the system to scan for new books, so downloads show in its library
    void requestLibraryScan();
    // Fetches m_tracks[m_track], then the next, then saves the book
    void startTrack(int generation);
    // Records the finished book's files and announces it
    void complete();
    // Renames a book's tracks with their position first, if their names don't sort in track
    // order, so the audiobook player and file lists keep them in order
    void numberTracks();
    // Ends the download, deleting the part file unless it was kept, and sets error. A
    // failed or cancelled audiobook takes its tracks saved so far, and their folder, too.
    void finish(const QString &error);
    void setPercent(int percent);
    // Starts the audiobook player on one file: --bookPlay <path>
    bool play(const QString &path);
    // Gives the player all of a book's tracks to add (as plain paths, one batch, so one
    // book), then plays the first once its database lists it. See NOTES.md.
    bool addThenPlay(const QStringList &tracks);
    void playWhenAdded();

    ProgressSync *m_sync;
    Session *m_session;
    Database *m_database;
    std::function<qint64()> m_freeSpace;
    int m_bookId = -1;
    int m_percent = 0;
    QString m_error;
    int m_revision = 0;
    QString m_downloadAccount;
    // The current download
    QPointer<QNetworkReply> m_reply;
    QFile m_part;
    QString m_fileName;      // from the server's Content-Disposition
    QString m_fallbackName;  // "<title>.<format>" if it doesn't give one
    QVariantMap m_entry;     // the list entry of the book downloading, to save
    QString m_title;         // the book's title, for file names the server doesn't give
    QList<QVariantMap> m_tracks;   // the files to fetch: one, or an audiobook's tracks
    int m_track = 0;         // the one fetching now
    QString m_folder;        // where they go
    bool m_ownFolder = false;   // m_folder was made for this book, so a failure removes it
    QStringList m_saved;     // tracks saved so far, in order
    qint64 m_totalBytes = 0; // of all of m_tracks
    qint64 m_doneBytes = 0;  // of those saved
    // Bumped per download, so callbacks for a cancelled one are ignored
    int m_generation = 0;
    // A book's first track to play once the player has added it, and since when
    QTimer *m_playTimer = nullptr;
    QString m_playPath;
    QElapsedTimer m_playWaiting;
};
