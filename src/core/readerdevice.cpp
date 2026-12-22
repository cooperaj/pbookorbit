#include "core/readerdevice.h"

#include <QObject>

#ifndef EMULATOR
#include "core/systemlibrary.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QFileInfo>
#include <QRegularExpression>
#include <inkview.h>
#include <memory>
#include <sqlite3.h>
#include <time.h>
#endif

namespace readerdevice {

static Snapshot failed(const QString &issue)
{
    Snapshot result;
    result.issue = issue;
    return result;
}

QString handlerStatus(const QString &path)
{
#ifdef EMULATOR
    Q_UNUSED(path);
    return "emulator";
#else
    const QByteArray handler(GetFileHandler(path.toUtf8().constData()));
    if (handler == "pbo-epub.app")
        return "pbo";
    if (handler == "eink-reader_with_blink.app")
        return "native";
    if (!handler.isEmpty())
        return "other";
    const auto *types = GetSupportedFileTypes();
    const int count = GetSupportedFileTypesLength();
    for (int i = 0; types && i < count; ++i) {
        if (QByteArray(types[i].extension).toLower() == "epub")
            return QByteArray(types[i].program).split(',').first() == "pbo-epub.app"
                ? "default-pbo" : "default-other";
    }
    return "missing";
#endif
}

QString issueMessage(const QString &issue)
{
    if (issue == "emulator")
        return QObject::tr("The emulator cannot read PocketBook positions.");
    if (issue == "firmware")
        return QObject::tr("This firmware has not been verified for sync.");
    if (issue == "folder")
        return QObject::tr("The book must be in Books on internal storage.");
    if (issue == "format")
        return QObject::tr("Only EPUB files are supported.");
    if (issue == "file")
        return QObject::tr("The local EPUB file is missing.");
    if (issue == "path")
        return QObject::tr("The file path differs from the original path.");
    if (issue == "handler")
        return QObject::tr("Select the native PocketBook reader for this EPUB.");
    if (issue == "database")
        return QObject::tr("Cannot open the PocketBook library.");
    if (issue == "schema")
        return QObject::tr("The PocketBook library structure is unsupported.");
    if (issue == "query")
        return QObject::tr("Cannot read the PocketBook library.");
    if (issue == "busy")
        return QObject::tr("The PocketBook library is busy. Try again shortly.");
    if (issue == "index")
        return QObject::tr("The EPUB is missing from the PocketBook library. Wait for the scan to finish.");
    if (issue == "profile")
        return QObject::tr("Cannot identify the active PocketBook profile.");
    if (issue == "hash")
        return QObject::tr("The library file identifier is missing or invalid.");
    if (issue == "duplicate")
        return QObject::tr("Multiple books share this file identifier.");
    if (issue == "ambiguous")
        return QObject::tr("Multiple library entries match this EPUB.");
    if (issue == "position")
        return QObject::tr("The saved reading position has an unsupported format.");
    if (issue == "length")
        return QObject::tr("The saved reading position is too long.");
    return QObject::tr("Cannot determine the reading position on this device.");
}

#ifdef EMULATOR
QHash<QString, QString> libraryPositions(QString *issue)
{
    if (issue)
        *issue = "emulator";
    return {};
}

Snapshot readEpub(const QString &) { return failed("emulator"); }
#else

static bool usesNativeReader(const QByteArray &program)
{
    // The PBookOrbit EPUB handler forwards the book to the native Blink reader.
    return program == "eink-reader_with_blink.app" || program == "pbo-epub.app";
}

static bool nativeReader(const QByteArray &path)
{
    const QByteArray handler(GetFileHandler(path.constData()));
    if (!handler.isEmpty())
        return usesNativeReader(handler);

    const auto *types = GetSupportedFileTypes();
    const int count = GetSupportedFileTypesLength();
    bool found = false;
    for (int i = 0; types && i < count; ++i) {
        if (QByteArray(types[i].extension).toLower() != "epub")
            continue;
        if (!usesNativeReader(QByteArray(types[i].program).split(',').first()))
            return false;
        found = true;
    }
    return found;
}

// One query keeps the active profile and book in the same SQLite snapshot.
// An empty profile name from InkView is usable only with one profile in the DB.
static const char POSITION_SQL[] =
    "SELECT p.name, s.position, typeof(f.fast_hash)='blob' AND length(f.fast_hash)=16,"
    " (SELECT count(DISTINCT b.id) FROM books_impl b JOIN files x ON x.book_id=b.id"
    "  WHERE x.fast_hash=f.fast_hash),"
    " (SELECT count(*) FROM profiles WHERE ?1='' OR name=?1)"
    " FROM files f JOIN folders d ON d.id=f.folder_id"
    " JOIN books_impl book ON book.id=f.book_id"
    " LEFT JOIN profiles p ON (?1='' OR p.name=?1)"
    " LEFT JOIN books_settings s ON s.bookid=f.book_id AND s.profileid=p.id"
    " WHERE f.storageid=1 AND d.name=?2 AND f.filename=?3 LIMIT 2";

using Library = std::unique_ptr<sqlite3, decltype(&sqlite3_close)>;
using Query = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;

static Library openLibrary()
{
    sqlite3 *handle = nullptr;
    const int opened = sqlite3_open_v2(USERDATA "/explorer-3/explorer-3.db", &handle,
                                       SQLITE_OPEN_READONLY, nullptr);
    Library db(handle, sqlite3_close);
    if (opened != SQLITE_OK)
        db.reset();
    else
        sqlite3_busy_timeout(handle, 200);
    return db;
}

static QString queryIssue(int rc)
{
    if (rc == SQLITE_BUSY || rc == SQLITE_LOCKED)
        return "busy";
    return rc == SQLITE_ERROR ? "schema" : "query";
}

static bool supportedFirmware()
{
    return systemlibrary::firmwareVersion().trimmed() == "U743k3.6.10.2854";
}

static const char PROFILE_SQL[] =
    "SELECT count(*), min(id), min(name) FROM profiles WHERE ?1='' OR name=?1";

static const char LIBRARY_SQL[] =
    "SELECT d.name || '/' || f.filename, s.opentime, s.position"
    " FROM files f JOIN folders d ON d.id=f.folder_id"
    " LEFT JOIN books_settings s ON s.bookid=f.book_id AND s.profileid=?1"
    " WHERE f.storageid=1 AND (d.name=?2 OR d.name GLOB ?3)"
    " AND lower(substr(f.filename,-5))='.epub'";

QHash<QString, QString> libraryPositions(QString *issue)
{
    const auto fail = [issue](const QString &code) -> QHash<QString, QString> {
        if (issue)
            *issue = code;
        return {};
    };
    if (issue)
        issue->clear();
    if (!supportedFirmware())
        return fail("firmware");
    auto db = openLibrary();
    if (!db)
        return fail("database");

    // Keep the profile statement on its one aggregate row until the file
    // scan finishes, so both statements use the same read transaction.
    sqlite3_stmt *profile = nullptr;
    int rc = sqlite3_prepare_v2(db.get(), PROFILE_SQL, -1, &profile, nullptr);
    Query lookup(profile, sqlite3_finalize);
    if (rc != SQLITE_OK)
        return fail(queryIssue(rc));
    const QByteArray current(GetCurrentProfile());
    if (sqlite3_bind_text(profile, 1, current.constData(), -1, SQLITE_TRANSIENT) != SQLITE_OK)
        return fail("query");
    rc = sqlite3_step(profile);
    if (rc != SQLITE_ROW)
        return fail(queryIssue(rc));
    if (sqlite3_column_int(profile, 0) != 1 || !sqlite3_column_bytes(profile, 2))
        return fail("profile");
    const qint64 id = sqlite3_column_int64(profile, 1);
    const QByteArray prefix = QByteArray::number(id) + '\0'
        + QByteArray(reinterpret_cast<const char *>(sqlite3_column_text(profile, 2))) + '\0';

    sqlite3_stmt *stmt = nullptr;
    rc = sqlite3_prepare_v2(db.get(), LIBRARY_SQL, -1, &stmt, nullptr);
    Query rows(stmt, sqlite3_finalize);
    if (rc != SQLITE_OK)
        return fail(queryIssue(rc));
    if (sqlite3_bind_int64(stmt, 1, id) != SQLITE_OK
        || sqlite3_bind_text(stmt, 2, FLASHDIR "/Books", -1, SQLITE_STATIC) != SQLITE_OK
        || sqlite3_bind_text(stmt, 3, FLASHDIR "/Books/*", -1, SQLITE_STATIC) != SQLITE_OK)
        return fail("query");

    QHash<QString, QString> result;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        const auto path = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(stmt, 0)));
        if (path.isEmpty())
            return fail("query");
        const qint64 opened = sqlite3_column_int64(stmt, 1);
        const int size = sqlite3_column_bytes(stmt, 2);
        QString fingerprint;
        if (opened > 0 || size > 0) {
            QByteArray data = prefix + QByteArray::number(opened) + '\0';
            if (size > 0)
                data.append(static_cast<const char *>(sqlite3_column_blob(stmt, 2)), size);
            fingerprint = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
        }
        // Never pick a position from two rows for the same path.
        auto it = result.find(path);
        if (it == result.end())
            result.insert(path, fingerprint);
        else
            it.value().clear();
    }
    if (rc != SQLITE_DONE)
        return fail(queryIssue(rc));
    return result;
}

static Snapshot localPosition(const QFileInfo &book)
{
    auto db = openLibrary();
    if (!db)
        return failed("database");

    sqlite3_stmt *stmt = nullptr;
    const int prepared = sqlite3_prepare_v2(db.get(), POSITION_SQL, -1, &stmt, nullptr);
    Query query(stmt, sqlite3_finalize);
    const QByteArray profile(GetCurrentProfile());
    if (prepared != SQLITE_OK)
        return failed(queryIssue(prepared));
    if (sqlite3_bind_text(stmt, 1, profile.constData(), -1, SQLITE_TRANSIENT) != SQLITE_OK
        || sqlite3_bind_text(stmt, 2, book.path().toUtf8().constData(), -1, SQLITE_TRANSIENT) != SQLITE_OK
        || sqlite3_bind_text(stmt, 3, book.fileName().toUtf8().constData(), -1, SQLITE_TRANSIENT) != SQLITE_OK)
        return failed("query");

    const int first = sqlite3_step(stmt);
    if (first == SQLITE_DONE)
        return failed("index");
    if (first != SQLITE_ROW)
        return failed(queryIssue(first));
    if (sqlite3_column_int(stmt, 4) != 1)
        return failed("profile");
    if (!sqlite3_column_int(stmt, 2))
        return failed("hash");
    if (sqlite3_column_int(stmt, 3) != 1)
        return failed("duplicate");

    Snapshot result;
    result.profile = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(stmt, 0)));
    const int size = sqlite3_column_bytes(stmt, 1);
    if (size > 0 && size <= 4096) {
        const auto bytes = static_cast<const char *>(sqlite3_column_blob(stmt, 1));
        static const QRegularExpression cfi(
            R"(\Apbr:/webkit\?##(epubcfi\(/6/[1-9][0-9]*!/4(?:/[0-9]+)+(?::[0-9]+)?\))\z)");
        result.position = cfi.match(QString::fromUtf8(bytes, size)).captured(1);
        if (result.position.isEmpty())
            return failed("position");
    } else if (size > 4096) {
        return failed("length");
    }
    if (result.profile.isEmpty())
        return failed("profile");
    const int next = sqlite3_step(stmt);
    if (next == SQLITE_ROW)
        return failed("ambiguous");
    if (next != SQLITE_DONE)
        return failed(queryIssue(next));
    return result;
}

Snapshot readEpub(const QString &path)
{
    const QFileInfo book(path);
    if (!supportedFirmware())
        return failed("firmware");
    if (!path.startsWith(FLASHDIR "/Books/"))
        return failed("folder");
    if (!path.endsWith(".epub", Qt::CaseInsensitive))
        return failed("format");
    if (!book.isFile())
        return failed("file");
    if (book.canonicalFilePath() != path)
        return failed("path");
    if (!nativeReader(path.toUtf8()))
        return failed("handler");

    auto result = localPosition(book);
    if (result.profile.isEmpty())
        return result;

    int task = -1, sub = -1, active = -1, activeSub = -1;
    FindTaskByBook(path.toUtf8().constData(), &task, &sub);
    GetActiveTask(&active, &activeSub);
    result.reader = task >= 0;
    result.active = result.reader && task == active && sub == activeSub;

    timespec mono{}, boot{};
    if (!clock_gettime(CLOCK_MONOTONIC, &mono) && !clock_gettime(CLOCK_BOOTTIME, &boot)) {
        result.utcMs = QDateTime::currentMSecsSinceEpoch();
        result.awakeMs = qint64(mono.tv_sec) * 1000 + mono.tv_nsec / 1000000;
        result.suspendMs = (qint64(boot.tv_sec) - mono.tv_sec) * 1000
                         + boot.tv_nsec / 1000000 - mono.tv_nsec / 1000000;
    }
    return result;
}
#endif

}
