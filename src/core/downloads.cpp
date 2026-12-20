#include "core/downloads.h"

#include "core/bookrecords.h"
#include "core/database.h"
#include "core/diagnostics.h"
#include "core/epubsetup.h"
#include "core/formats.h"
#include "core/openbook.h"
#include "core/progresssync.h"
#include "core/session.h"
#include "core/systemlibrary.h"

#include <common_utilities/einkinterface.h>
#include <inkview.h>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QTimer>
#include <QUrl>

// Download folders: ebooks to Books, audiobooks to Audio Books (where the audiobook player
// looks). /mnt/ext1/... on the device, ./system/mnt/ext1/... in the emulator.
static const char *BOOKS_DIR = FLASHDIR "/Books";
static const char *AUDIOBOOKS_DIR = AUDIOBOOKS_DEFAULT_PATH;
// The system audiobook player (Audiobooks on the home screen)
static const char *AUDIOBOOKS_APP = "/ebrmain/bin/audio_books.app";

// Audiobook formats, as in BookOrbit's AUDIO_FORMAT_LIST

// Folder for a file of this format
static QString folderFor(const QString &format)
{
    return QString::fromUtf8(isAudioFormat(format) ? AUDIOBOOKS_DIR : BOOKS_DIR);
}

// A file name the device accepts: no path separators or other awkward characters
static QString safeFileName(QString name)
{
    name.replace(QRegularExpression(R"([/\\:*?"<>|\x00-\x1f])"), "_");
    name = name.trimmed();
    while (name.startsWith('.'))
        name.remove(0, 1);   // not hidden
    return name.left(200);
}

// The file name from a Content-Disposition header, preferring the UTF-8 filename*, e.g.
// attachment; filename="Dune (2007).m4b"; filename*=UTF-8''Dune%20%282007%29.m4b
static QString dispositionFileName(const QByteArray &header)
{
    static const QRegularExpression extended(R"(filename\*\s*=\s*UTF-8''([^;\s]+))",
                                             QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression plain(R"(filename\s*=\s*"([^"]*)\")",
                                          QRegularExpression::CaseInsensitiveOption);
    const QString text = QString::fromUtf8(header);
    QRegularExpressionMatch match = extended.match(text);
    if (match.hasMatch())
        return QUrl::fromPercentEncoding(match.captured(1).toLatin1());
    match = plain.match(text);
    return match.hasMatch() ? match.captured(1) : QString();
}

// Compares names as a file list sorting numbers by value does: "2 x" before "10 x".
// QCollator's numeric mode needs ICU, which the device's Qt may lack.
static int naturalCompare(const QString &a, const QString &b)
{
    int i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (a.at(i).isDigit() && b.at(j).isDigit()) {
            int ei = i, ej = j;
            while (ei < a.size() && a.at(ei).isDigit())
                ei++;
            while (ej < b.size() && b.at(ej).isDigit())
                ej++;
            // By value: without leading zeros, longer is bigger, else digit by digit
            QStringView x = QStringView(a).mid(i, ei - i), y = QStringView(b).mid(j, ej - j);
            while (x.size() > 1 && x.front() == '0')
                x = x.mid(1);
            while (y.size() > 1 && y.front() == '0')
                y = y.mid(1);
            if (x.size() != y.size())
                return x.size() < y.size() ? -1 : 1;
            if (const int c = x.compare(y))
                return c;
            i = ei;
            j = ej;
            continue;
        }
        const QChar x = a.at(i).toLower(), y = b.at(j).toLower();
        if (x != y)
            return x < y ? -1 : 1;
        i++;
        j++;
    }
    return (a.size() - i) < (b.size() - j) ? -1 : (a.size() - i) > (b.size() - j) ? 1 : 0;
}

static QString downloadAccount(const Session &session)
{
    return session.downloadAccount();
}

Downloads::Downloads(Session *session, Database *database, std::function<qint64()> freeSpace,
                     QObject *parent)
    : QObject(parent)
    , m_session(session)
    , m_database(database)
    , m_freeSpace(freeSpace ? std::move(freeSpace) : [] {
        return QStorageInfo(QString::fromUtf8(FLASHDIR)).bytesAvailable();
    })
{
    m_sync = new ProgressSync(this, session, database, [session] { return downloadAccount(*session); });
    connect(m_sync, &ProgressSync::sessionsChanged, this, &Downloads::sessionSyncChanged);
    connect(m_sync, &ProgressSync::changed, this, &Downloads::syncChanged);
    connect(this, &Downloads::syncChanged, this, &Downloads::syncBooksChanged);
    connect(this, &Downloads::changed, this, &Downloads::syncBooksChanged);
    connect(m_session, &Session::ended, this, [this] {
        m_downloadAccount.clear();
    });

    // Logs the scanner's replies to requestLibraryScan()
    if (auto *platform = pocketbook::utilities::einkPlatform()) {
        platform->addHandlerForInkvewEvents([](int type, int, int) {
            if (type == EVT_SCANSTOPPED)
                diagnostics::trace("library scan finished");
        });
    }
}

void Downloads::entriesChanged()
{
    m_revision++;
    emit changed();
}

QVariantList Downloads::downloadedBooks() const
{
    QVariantList books;
    for (const Database::Book &record : m_database->booksWithFiles()) {
        // Formats on the device, e.g. ["epub"], for the content type filter, and their files
        QStringList formats;
        QStringList paths;
        for (const QString &path : record.files) {
            if (QFileInfo::exists(path)) {
                // Once per format, not per audiobook track
                bookrecords::addNew(formats, {QFileInfo(path).suffix().toLower()});
                paths.append(path);
            }
        }
        if (formats.isEmpty())
            continue;
        QVariantMap book = record.entry;
        book.insert("downloadedFormats", formats);
        book.insert("devicePaths", paths);
        books.append(book);
    }
    return books;
}

QStringList Downloads::formatsOnDevice(int bookId) const
{
    QStringList formats;
    for (const QString &path : m_database->bookFiles(bookId)) {
        if (QFileInfo::exists(path))
            bookrecords::addNew(formats, {QFileInfo(path).suffix().toLower()});   // once per track's format
    }
    return formats;
}

QStringList Downloads::kindsOnDevice(int bookId) const
{
    QStringList kinds;
    for (const QString &format : formatsOnDevice(bookId)) {
        if (!kinds.contains(mediaKind(format)))
            kinds.append(mediaKind(format));
    }
    return kinds;
}

QString Downloads::kindOf(const QString &format) const
{
    return mediaKind(format);
}

QStringList Downloads::formatsOf(const QString &kind) const
{
    return kind == "audiobook" ? audioFormats() : ebookFormats();
}

QStringList Downloads::pathsOnDevice(int bookId) const
{
    QStringList paths;
    for (const QString &path : m_database->bookFiles(bookId)) {
        if (QFileInfo::exists(path))
            paths.append(path);
    }
    return paths;
}

bool Downloads::remove(int bookId, const QString &kind)
{
    // Missing files count as deleted. Notes and positions beside the book (KOReader's .sdr
    // folder) are left, as is the database entry.
    bool deleted = true;
    QSet<QString> folders;   // where the deleted files were
    m_database->transaction([&] {
        for (const QString &path : m_database->bookFiles(bookId)) {
            if (!kind.isEmpty() && mediaKind(QFileInfo(path).suffix()) != kind)
                continue;
            if (QFileInfo::exists(path) && !QFile::remove(path)) {
                diagnostics::log(QString("book %1: can't delete %2").arg(bookId).arg(path));
                deleted = false;
            } else {
                diagnostics::trace(QString("book %1 deleted from %2").arg(bookId).arg(path));
                m_database->removeBookFile(path);
                m_sync->removed(path);
                folders.insert(QFileInfo(path).absolutePath());
            }
        }
    });
    // An audiobook's own folder, once its tracks are gone. rmdir() leaves a folder that
    // still has anything in it, and Audio Books itself stays.
    const QString audiobooks = QFileInfo(QString::fromUtf8(AUDIOBOOKS_DIR)).absoluteFilePath();
    for (const QString &folder : folders) {
        if (folder.startsWith(audiobooks + "/"))
            QDir().rmdir(folder);
    }
    // So the system library drops it too
    requestLibraryScan();
    m_revision++;
    emit changed();
    return deleted;
}

bool Downloads::isOnDevice(int bookId) const
{
    for (const QString &path : m_database->bookFiles(bookId)) {
        if (QFileInfo::exists(path))
            return true;
    }
    return false;
}

QVariantMap Downloads::fileToDownload(const QVariantMap &book, int fileId) const
{
    // The one asked for, or else the book in its main format
    QVariantMap chosen;
    for (const QVariantMap &file : bookrecords::bookFiles(book)) {
        if (fileId < 0 || file.value("id").toInt() == fileId) {
            chosen = file;
            break;
        }
    }
    if (chosen.isEmpty())
        return chosen;

    // Destination: "Books" or "Audio Books"
    const QString format = chosen.value("format").toString();
    chosen.insert("folder", QFileInfo(folderFor(format)).fileName());
    // An audiobook comes with all its tracks
    if (isAudioFormat(format)) {
        chosen.insert("sizeBytes", bookrecords::downloadSize(book, chosen));
        chosen.insert("tracks", qMax(1, int(bookrecords::audioTracks(book, format).size())));
    } else {
        chosen.insert("tracks", 1);
    }
    return chosen;
}

void Downloads::download(const QVariantMap &book, int fileId)
{
    if (m_bookId != -1)
        return;   // one at a time
    const int bookId = book.value("id").toInt();
    const QVariantMap file = fileToDownload(book, fileId);
    m_generation++;
    m_downloadAccount = downloadAccount(*m_session);
    m_bookId = bookId;
    m_percent = 0;
    m_error.clear();
    // finish() deletes whatever these name, so never point them at a finished book
    m_part.setFileName(QString());
    m_saved.clear();
    m_ownFolder = false;
    emit changed();
    if (file.isEmpty()) {
        finish(tr("This book has no file to download"));
        return;
    }

    const QString format = file.value("format").toString();
    m_title = safeFileName(book.value("title").toString());
    if (m_title.isEmpty())
        m_title = QString("Book %1").arg(bookId);
    // The server's list entry, without the fields the list adds
    m_entry = book;
    for (const char *added : {"loaded", "section", "sectionLabel", "sectionStart", "statusText", "seriesText"})
        m_entry.remove(added);

    // One file, or all of an audiobook's tracks in this format
    m_tracks = bookrecords::audioTracks(book, format);
    if (m_tracks.size() < 2)
        m_tracks = {file};
    m_track = 0;
    m_totalBytes = 0;
    m_doneBytes = 0;
    for (const QVariantMap &track : m_tracks)
        m_totalBytes += track.value("sizeBytes").toLongLong();

    m_folder = folderFor(format);
    const QString folderName = file.value("folder").toString();
    if (!QDir().mkpath(m_folder)) {
        finish(tr("Can't create the %1 folder").arg(folderName));
        return;
    }
    if (m_tracks.size() > 1) {
        // A folder of its own, as the audiobook player expects of a book in several files,
        // without mixing it into another book's folder of the same name. An empty one will
        // do, as one left when its tracks were deleted some other way.
        const auto taken = [](const QString &path) {
            return QFileInfo::exists(path)
                && !(QFileInfo(path).isDir()
                     && QDir(path).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System));
        };
        QString path = QString("%1/%2").arg(m_folder, m_title);
        for (int n = 2; taken(path); n++)
            path = QString("%1/%2 (%3)").arg(m_folder, m_title).arg(n);
        if (!QDir().mkpath(path)) {
            finish(tr("Can't create a folder in %1").arg(folderName));
            return;
        }
        m_folder = path;
        m_ownFolder = true;
    }
    diagnostics::trace(QString("book %1 download: %2 file(s), %3 bytes, to %4")
                         .arg(bookId).arg(m_tracks.size()).arg(m_totalBytes).arg(m_folder));
    startTrack(m_generation);
}

void Downloads::startTrack(int generation)
{
    const QVariantMap file = m_tracks.at(m_track);
    const QString format = file.value("format").toString();
    const int fileId = file.value("id").toInt();
    const int bookId = m_bookId;
    m_fileName.clear();
    m_fallbackName = m_tracks.size() > 1
        ? QString("%1 - %2.%3").arg(m_track + 1, int(QString::number(m_tracks.size()).size()), 10, QChar('0')).arg(m_title, format)
        : m_title + "." + format;
    m_part.setFileName(QString("%1/.pbookorbit-%2.part").arg(m_folder).arg(fileId));
    if (!m_part.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        finish(tr("Can't write to the %1 folder: %2")
                   .arg(QFileInfo(folderFor(format)).fileName(), m_part.errorString()));
        return;
    }

    m_session->startStream(QString("/books/files/%1/download").arg(fileId),
        [this, generation, bookId](QNetworkReply *reply) {
            if (generation != m_generation) {
                // Cancelled while signing in
                reply->abort();
                reply->deleteLater();
                return;
            }
            m_reply = reply;
            connect(reply, &QNetworkReply::metaDataChanged, this, [this, reply]() {
                const QString name = dispositionFileName(reply->rawHeader("Content-Disposition"));
                if (!name.isEmpty())
                    m_fileName = safeFileName(name);
            });
            connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
                const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                if (status != 200 && status != 206)
                    return;   // an error message, not the book
                const QByteArray data = reply->readAll();
                if (m_part.write(data) != data.size()) {
                    m_error = tr("Can't write the book: %1").arg(m_part.errorString());
                    reply->abort();
                }
            });
            connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
                // Over all the tracks if their sizes are known, else this one's
                if (m_totalBytes > 0)
                    setPercent(int(qMin<qint64>(100, (m_doneBytes + received) * 100 / m_totalBytes)));
                else if (total > 0)
                    setPercent(int((m_track * 100 + received * 100 / total) / m_tracks.size()));
            });
            connect(reply, &QNetworkReply::finished, this, [this, reply, generation, bookId]() {
                reply->deleteLater();
                if (generation != m_generation)
                    return;   // cancelled
                const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                diagnostics::trace(QString("book %1 download %2/%3 -> %4, %5 bytes")
                                     .arg(bookId).arg(m_track + 1).arg(m_tracks.size())
                                     .arg(status ? QString::number(status) : reply->errorString())
                                     .arg(m_part.size()));
                if (reply->error() != QNetworkReply::NoError) {
                    finish(!m_error.isEmpty() ? m_error
                           : status ? tr("The server couldn't send the book (HTTP %1)").arg(status)
                                    : reply->errorString());
                    return;
                }
                m_part.close();
                m_reply = nullptr;

                // Keep the server's name, without overwriting a different book or track
                // with the same name
                const QString name = m_fileName.isEmpty() ? m_fallbackName : m_fileName;
                const QFileInfo info(name);
                QString path = QString("%1/%2").arg(m_folder, name);
                for (int n = 2; QFileInfo::exists(path); n++)
                    path = QString("%1/%2 (%3).%4").arg(m_folder, info.completeBaseName()).arg(n).arg(info.suffix());
                if (!m_part.rename(path)) {
                    finish(tr("Can't save the book: %1").arg(m_part.errorString()));
                    return;
                }
                m_part.setFileName(QString());   // a track of the book now, not the part file
                m_saved.append(path);
                m_doneBytes += m_tracks.at(m_track).value("sizeBytes").toLongLong();

                if (++m_track < m_tracks.size()) {
                    startTrack(generation);
                    return;
                }
                complete();
            });
        },
        [this, generation](int, const QString &message) {
            if (generation == m_generation)
                finish(message);
        });
}

void Downloads::numberTracks()
{
    if (m_saved.size() < 2)
        return;
    // In order already, as most are ("01 Chapter 1.mp3", "02 ...")?
    bool ordered = true;
    for (int i = 1; i < m_saved.size() && ordered; i++)
        ordered = naturalCompare(QFileInfo(m_saved.at(i - 1)).fileName(), QFileInfo(m_saved.at(i)).fileName()) < 0;
    if (ordered)
        return;

    // "001 - <name>". Through temporary names first, in case a new name is an old one.
    const int digits = int(QString::number(m_saved.size()).size());
    QStringList names;
    for (int i = 0; i < m_saved.size(); i++) {
        const QString path = QString("%1/.pbookorbit-track-%2").arg(m_folder).arg(i);
        names.append(QFileInfo(m_saved.at(i)).fileName());
        if (!QFile::rename(m_saved.at(i), path)) {
            diagnostics::log("can't number the tracks of " + m_folder);
            names.removeLast();
            // Put back those already moved; the server's names still play
            for (int j = 0; j < i; j++) {
                const QString back = QString("%1/%2").arg(m_folder, names.at(j));
                if (QFile::rename(m_saved.at(j), back))
                    m_saved[j] = back;
            }
            return;
        }
        m_saved[i] = path;
    }
    for (int i = 0; i < m_saved.size(); i++) {
        const QString path = QString("%1/%2 - %3").arg(m_folder).arg(i + 1, digits, 10, QChar('0')).arg(names.at(i));
        if (QFile::rename(m_saved.at(i), path))
            m_saved[i] = path;
    }
}

void Downloads::complete()
{
    numberTracks();
    const int bookId = m_bookId;
    m_database->transaction([&] {
        m_database->saveBook(bookId, m_entry);
        for (const QString &path : m_saved)
            m_database->addBookFile(bookId, path);
        if (m_tracks.size() == 1 && m_tracks.first().value("format").toString().toLower() == "epub"
                && m_downloadAccount == downloadAccount(*m_session) && !m_downloadAccount.isEmpty()) {
            const auto &path = m_saved.first();
            m_database->recordEpubSource(path, m_downloadAccount, m_tracks.first().value("id").toInt());
            QFile file(path);
            if (file.size() > 0 && file.size() <= 16 * 1024 * 1024 && file.open(QIODevice::ReadOnly)) {
                QCryptographicHash digest(QCryptographicHash::Sha256);
                if (digest.addData(&file))
                    m_database->saveReaderCheck(path, "download", "source",
                        {{"sha256", QString::fromLatin1(digest.result().toHex())}});
            }
        }
    });
    diagnostics::trace(QString("book %1 saved as %2%3")
                         .arg(bookId)
                         .arg(m_saved.isEmpty() ? QString() : m_saved.first())
                         .arg(m_saved.size() > 1 ? QString(" and %1 more").arg(m_saved.size() - 1) : QString()));
    m_saved.clear();         // the book now, which finish() mustn't delete
    m_ownFolder = false;
    m_tracks.clear();
    requestLibraryScan();
    m_reply = nullptr;
    m_bookId = -1;
    m_percent = 0;
    m_revision++;
    emit changed();
    emit downloaded(bookId);
}

void Downloads::requestLibraryScan()
{
    // Undocumented: the SDK has no call to add a book to the library. This broadcasts
    // EVT_STARTSCAN to other tasks (OTHERTASKS, -3) so the resident scanner service
    // rescans, as pbweb does and the firmware does in PBScanClient::startDeviceScan. It
    // replies with EVT_SCANSTOPPED. See NOTES.md.
    const int rc = SendEventTo(OTHERTASKS, EVT_STARTSCAN, 0, 0);
    (rc < 0 ? diagnostics::log : diagnostics::trace)(QString("library scan requested -> %1").arg(rc));
}

void Downloads::cancel()
{
    if (m_bookId == -1)
        return;
    m_generation++;   // the reply's handlers ignore it from now on
    if (m_reply)
        m_reply->abort();
    finish(QString());
}

void Downloads::finish(const QString &error)
{
    // The part file, if any (download() and a successful save clear its name)
    if (m_part.isOpen())
        m_part.close();
    if (!m_part.fileName().isEmpty() && m_part.exists())
        m_part.remove();
    m_part.setFileName(QString());
    // An audiobook's tracks saved before it failed: half a book isn't one
    for (const QString &path : m_saved)
        QFile::remove(path);
    m_saved.clear();
    if (m_ownFolder)
        QDir().rmdir(m_folder);   // only if empty, so nothing else goes with it
    m_ownFolder = false;
    m_tracks.clear();
    m_reply = nullptr;
    m_bookId = -1;
    m_percent = 0;
    m_error = error;
    if (!error.isEmpty())
        diagnostics::log("download failed: " + error);
    emit changed();
}

void Downloads::setPercent(int percent)
{
    if (percent == m_percent)
        return;
    m_percent = percent;
    emit changed();
}

QSet<QString> Downloads::recordedPaths() const
{
    return m_database->allBookFiles();
}

void Downloads::addExisting(const QList<Existing> &books)
{
    if (books.isEmpty())
        return;
    m_database->transaction([&] {
        for (const Existing &book : books) {
            m_database->saveBook(book.bookId, book.entry);
            m_database->addBookFile(book.bookId, book.path);
            diagnostics::trace(QString("book %1 found at %2").arg(book.bookId).arg(book.path));
        }
    });
    m_revision++;
    emit changed();
}

QVariantList Downloads::appsFor(const QString &format) const
{
    // One entry per extensions.cfg line for the format. The emulator reads its file twice,
    // so apps can repeat.
    QStringList apps;
    const iv_filetype *types = GetSupportedFileTypes();
    const int count = GetSupportedFileTypesLength();
    for (int i = 0; types && i < count; i++) {
        if (!types[i].extension || QString::fromUtf8(types[i].extension).compare(format, Qt::CaseInsensitive) != 0)
            continue;
        // "koreader.app,eink-reader_with_blink.app,eink-reader_with_epub2.app"
        for (const QString &app : QString::fromUtf8(types[i].program ? types[i].program : "").split(',', Qt::SkipEmptyParts)) {
            if (!apps.contains(app.trimmed()))
                apps.append(app.trimmed());
        }
    }

    QVariantList result;
    for (const QString &app : apps) {
        // Names come from language strings named after the app: "@eink-reader_with_blink"
        // is "PB Reader (EPUB 3)". Other apps have none unless the user adds one (e.g.
        // "@koreader=KOReader") to the language file on their storage.
        QString base = app;
        if (base.endsWith(".app"))
            base.chop(4);
        const QByteArray key = ("@" + base).toUtf8();
        const char *text = GetLangText(key.constData());
        const QString name = text && key != text ? QString::fromUtf8(text) : base;
        result.append(QVariantMap{{"app", app}, {"name", name}});
    }
    return result;
}

bool Downloads::openWith(int bookId, const QString &format, const QString &app)
{
    QString path;
    for (const QString &candidate : m_database->bookFiles(bookId)) {
        if (QFileInfo::exists(candidate) && QFileInfo(candidate).suffix().compare(format, Qt::CaseInsensitive) == 0)
            path = candidate;
    }
    if (path.isEmpty())
        return false;
    const QByteArray file = path.toUtf8();
    SetFileHandler(file.constData(), app.toUtf8().constData());
    m_sync->opened(bookId, path);
    const int rc = openBook(file, "", OB_ADDTOLAST | OB_WITHRETURN);
    (rc < 0 ? diagnostics::log : diagnostics::trace)(QString("OpenBook %1 with %2 -> %3").arg(path, app).arg(rc));
    return true;
}

bool Downloads::play(const QString &path)
{
    // OpenBook() uses extensions.cfg, which lists no audiobook formats (only mp3, for the
    // music player), so it fails with "Unknown book type". The audiobook app takes
    // --bookPlay <path> (see its parseArguments()). OpenTask starts it, or passes the
    // arguments to a running instance and brings it forward.
    const QByteArray file = path.toUtf8();
    const char *args[] = {"--bookPlay", file.constData()};
    const int rc = OpenTask(AUDIOBOOKS_APP, 2, args, TASK_MAKEACTIVE);
    (rc < 0 ? diagnostics::log : diagnostics::trace)(QString("OpenTask %1 --bookPlay %2 -> %3").arg(AUDIOBOOKS_APP, path).arg(rc));
    return rc >= 0;
}

// How often to look whether the player has added a book, and how long for. Where its
// database can't be read, it plays after PLAY_UNKNOWN_MS.
static const int PLAY_POLL_MS = 500;
static const int PLAY_GIVE_UP_MS = 30000;
static const int PLAY_UNKNOWN_MS = 5000;

bool Downloads::addThenPlay(const QStringList &tracks)
{
    // --bookPlay on one MP3 track makes a book of that track alone: the player's search
    // of its folder for the book's other tracks never matches them (firmware 6.10), and
    // they become a second book when it next looks through Audio Books. Paths given
    // without --bookPlay it adds together, grouped as its own scan groups them (by folder,
    // album, artist and year), so it plays the whole book once that's done.
    QList<QByteArray> files;
    for (const QString &track : tracks)
        files.append(track.toUtf8());
    std::vector<const char *> args;
    for (const QByteArray &file : files)
        args.push_back(file.constData());
    const int rc = OpenTask(AUDIOBOOKS_APP, int(args.size()), args.data(), TASK_MAKEACTIVE);
    (rc < 0 ? diagnostics::log : diagnostics::trace)(
        QString("OpenTask %1 with %2 tracks to add -> %3").arg(AUDIOBOOKS_APP).arg(tracks.size()).arg(rc));
    if (rc < 0)
        return false;

    if (!m_playTimer) {
        m_playTimer = new QTimer(this);
        m_playTimer->setInterval(PLAY_POLL_MS);
        connect(m_playTimer, &QTimer::timeout, this, &Downloads::playWhenAdded);
    }
    m_playPath = tracks.first();
    m_playWaiting.start();
    m_playTimer->start();
    return true;
}

void Downloads::playWhenAdded()
{
    const std::optional<bool> added = systemlibrary::inAudiobookPlayer(m_playPath);
    const qint64 waited = m_playWaiting.elapsed();
    if (added == true || (!added && waited >= PLAY_UNKNOWN_MS)) {
        m_playTimer->stop();
        diagnostics::trace(QString("audiobook player %1 after %2 ms")
                             .arg(added ? "has the book" : "may have the book").arg(waited));
        play(m_playPath);
    } else if (waited >= PLAY_GIVE_UP_MS) {
        // It shows its library, where the book will be once it's added
        m_playTimer->stop();
        diagnostics::log(QString("audiobook player hasn't added %1 after %2 ms").arg(m_playPath).arg(waited));
    }
}

int Downloads::epubFileId(int bookId, const QString &path) const
{
    return m_database->epubFileId(bookId, path, downloadAccount(*m_session));
}

bool Downloads::syncSessions() const { return m_sync->sessionsEnabled; }
void Downloads::setSyncSessions(bool enabled) { m_sync->enableSessions(enabled); }
QString Downloads::syncSessionStatus() const { return m_sync->sessionStatus; }
int Downloads::syncSessionCount() const { return m_sync->sessionCount; }
int Downloads::syncSessionSeconds() const { return m_sync->sessionSeconds; }
void Downloads::syncRetrySessions() { m_sync->retrySessions(); }

// The association belongs to the device. Changing it never grants sync consent.
QString Downloads::epubStartupStatus() const
{
    return EpubSetup(QString::fromUtf8(FLASHDIR)).status();
}

QString Downloads::setEpubStartup(bool enabled)
{
    const auto result = EpubSetup(QString::fromUtf8(FLASHDIR)).setEnabled(enabled);
    diagnostics::log(QString("EPUB startup requested=%1 result=%2").arg(enabled).arg(result));
    return result;
}

bool Downloads::syncEnabled() const { return m_sync->enabled; }
QVariantList Downloads::syncBooks() const { return m_sync->books(); }
QString Downloads::syncReason() const { return m_sync->display()->reason; }
bool Downloads::syncLogging() const { return m_sync->logging(); }
void Downloads::setSyncLogging(bool enabled) { m_sync->setLogging(enabled); }
void Downloads::syncSelect(const QString &path) { m_sync->inspect(path); }
QString Downloads::syncStatus() const { return m_sync->display()->status; }
QString Downloads::syncTitle() const { return m_sync->display()->title; }
QString Downloads::syncLocal() const { return m_sync->display()->local.cfi; }
QString Downloads::syncRemote() const { return m_sync->display()->remote.cfi; }
double Downloads::syncLocalPercent() const { return m_sync->display()->local.percentage; }
double Downloads::syncRemotePercent() const { return m_sync->display()->remote.percentage; }
bool Downloads::syncCanUpload() const { return m_sync->display()->canUpload(); }
bool Downloads::syncCanOpenServer() const { return m_sync->display()->canOpen(); }
void Downloads::setSyncEnabled(bool enabled) { m_sync->enable(enabled); }
void Downloads::syncNow() { m_sync->refreshDisplay(); }
void Downloads::syncUseLocal() { m_sync->display()->check(ProgressSync::Upload); }
void Downloads::syncUseServer() { m_sync->display()->check(ProgressSync::Open); }

#ifdef PBOOKORBIT_TESTS
void Downloads::sampleReaderForTest() { m_sync->sampleForTest(); }

void Downloads::scanForTest(const QHash<QString, QString> &positions)
{
    m_sync->library = [positions](QString *) { return positions; };
    m_sync->scan();
}

void Downloads::setReaderDeviceForTest(std::function<readerdevice::Snapshot(const QString &)> device)
{
    m_sync->read = std::move(device);
}
#endif

bool Downloads::open(int bookId, const QString &kind)
{
    // The ebook, if both are present, and an audiobook's first track (its files are
    // recorded in track order)
    QString path;
    for (const QString &candidate : m_database->bookFiles(bookId)) {
        if (!kind.isEmpty() && mediaKind(QFileInfo(candidate).suffix()) != kind)
            continue;
        if (!QFileInfo::exists(candidate))
            continue;
        if (path.isEmpty() || (isAudioFormat(QFileInfo(path).suffix()) && !isAudioFormat(QFileInfo(candidate).suffix())))
            path = candidate;
    }
    if (path.isEmpty())
        return false;
    if (isAudioFormat(QFileInfo(path).suffix())) {
        // All of its tracks, in track order, if it has several
        QStringList tracks;
        for (const QString &candidate : m_database->bookFiles(bookId)) {
            if (QFileInfo::exists(candidate) && isAudioFormat(QFileInfo(candidate).suffix()))
                tracks.append(candidate);
        }
        if (tracks.size() > 1 && systemlibrary::inAudiobookPlayer(path) != true)
            return addThenPlay(tracks);
        return play(path);
    }
    m_sync->opened(bookId, path);
    // Adds it to the system's recent books, and returns here when the reader closes
    const int rc = openBook(path.toUtf8(), "", OB_ADDTOLAST | OB_WITHRETURN);
    (rc < 0 ? diagnostics::log : diagnostics::trace)(QString("OpenBook %1 -> %2").arg(path).arg(rc));
    return true;
}
