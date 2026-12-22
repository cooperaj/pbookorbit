#pragma once

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <functional>

struct sqlite3;
struct sqlite3_stmt;

// The app's SQLite database (pbookorbit.db, in the system config folder):
//
//   settings     key/value: the login (username, refreshToken) and app settings. Values
//                are text, 0/1, or a JSON array for lists.
//   books        cache of BookOrbit books by id. data holds the server's list entry as
//                JSON, so the stored fields can change without a schema change. Fields
//                worth querying (title, series) are generated columns; add more with
//                ALTER TABLE ... ADD COLUMN ... GENERATED.
//   book_files   files of those books on the device, downloaded or found. A book can have
//                two: an ebook and an audiobook.
//   epub_sources  file IDs of downloaded EPUBs, scoped to a server and user
//   reader_sessions pending reading sessions for each download, in insertion order
//   book_details those books' full details (GET /books/:id), for offline
//   authors      BookOrbit authors by id: the authors list's entry and their details
//                (GET /authors/:id), each as JSON, for offline
//   collections  the user's collections in their order, and each one's book ids
//   collection_books
//   list_cache   what the lists last showed, by name, as JSON: shown at startup while
//                the server's lists load
//   group_details what looking up a series', collection's or author's books found
//                (formats, counts, cover versions, a collection's authors, an author's
//                series), by kind and id, for the rows seen. Shown with the list until
//                looked up again.
//
// Uses the system libsqlite3 (linked by libcommon_utilities), which every device has. Qt's
// Sql module isn't used because the firmware may not ship it.
//
// If the database can't be opened, reads return empty and writes do nothing, so the app
// still runs, signed out.
class Database
{
public:
    explicit Database(const QString &path);
    ~Database();
    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;

    // Settings. A missing key reads as "", false or an empty list.
    QString text(const QString &key) const;
    void setText(const QString &key, const QString &value);
    bool flag(const QString &key) const;
    void setFlag(const QString &key, bool value);
    QStringList list(const QString &key) const;
    void setList(const QString &key, const QStringList &value);
    void remove(const QString &key);

    // Saves a book's list entry, replacing any existing one
    void saveBook(int bookId, const QVariantMap &entry);
    // Replaces the list entries of those books already saved, ignoring the rest. Returns
    // how many changed.
    int updateBooks(const QList<QVariantMap> &entries);
    // Records a downloaded file for a book. The book must already be saved.
    void addBookFile(int bookId, const QString &path);
    void recordEpubSource(const QString &path, const QString &account, int fileId);
    bool hasEpubSource(const QString &path) const;
    QVariantList syncFiles(const QString &account) const;
    int epubFileId(int bookId, const QString &path, const QString &account) const;
    // Source rows scope checks to a download and account.
    QVariantList pendingReaders(const QString &account, const QString &lab) const;
    QVariantMap readerTarget(const QString &account, const QString &lab) const;
    QVariantMap readerCheck(const QString &path, const QString &lab, const QString &profile) const;
    bool saveReaderCheck(const QString &path, const QString &lab, const QString &profile,
                         const QVariantMap &state);
    // Session IDs are unique per account. A duplicate never replaces the original payload.
    bool enqueueSession(const QString &account, const QString &path, const QString &profile,
                        const QVariantMap &payload);
    bool updatePendingSession(const QString &account, const QString &sessionId, const QVariantMap &payload);
    QVariantList pendingSessions(const QString &account) const;
    bool removeSession(const QString &account, const QString &sessionId);
    void clearSessions(const QString &account);
    void removeBookFile(const QString &path);
    // The book's recorded files, whether or not they still exist
    QStringList bookFiles(int bookId) const;
    // Every recorded book file, whether or not it still exists
    QSet<QString> allBookFiles() const;
    // Books with recorded files, by title
    struct Book {
        int id;
        QVariantMap entry;
        QStringList files;
    };
    QList<Book> booksWithFiles() const;

    // Saves a saved book's details. Does nothing for other books.
    void saveBookDetails(int bookId, const QVariantMap &details);
    // A book's saved details, or empty
    QVariantMap bookDetails(int bookId) const;

    // Saves authors' list entries (id, name, sortName, imageUrl, ...)
    void saveAuthors(const QList<QVariantMap> &entries);
    void saveAuthorDetails(int authorId, const QVariantMap &details);
    // Saved authors with these names: list entry and details, either possibly empty
    struct Author {
        int id;
        QVariantMap entry;
        QVariantMap details;
    };
    QHash<QString, Author> authorsNamed(const QStringList &names) const;
    QVariantMap authorDetails(int authorId) const;

    // Replaces the saved collections with these, in this order. Collections still there
    // keep their book ids.
    void saveCollections(const QList<QVariantMap> &entries);
    // Adds one to the end, unless it's there
    void addCollection(const QVariantMap &entry);
    // Deletes one, with its book ids
    void deleteCollection(int collectionId);
    // A collection's book ids, newest first
    void saveCollectionBooks(int collectionId, const QVariantList &bookIds);
    struct Collection {
        QVariantMap entry;
        QVariantList bookIds;
    };
    QList<Collection> collections() const;
    // A saved collection's book ids, newest first
    QVariantList collectionBookIds(int collectionId) const;

    // A list's last rows, shown while the server's load. Cleared on sign-out, with the
    // group details.
    void saveListCache(const QString &name, const QVariantMap &data);
    QVariantMap listCache(const QString &name) const;
    // Keeps the count most recently saved of the list caches whose names start with prefix
    // (by their savedAt), and deletes the rest
    void keepListCaches(const QString &prefix, int count);
    void clearCaches();
    // What a group's books were found to have, kind being "series", "collections" or "authors"
    void saveGroupDetails(const QString &kind, int id, const QVariantMap &details);
    // Every saved group's of a kind, by id
    QHash<int, QVariantMap> groupDetails(const QString &kind) const;
    // Deletes the saved details of a kind's groups other than these
    void keepGroupDetails(const QString &kind, const QList<int> &ids);

    // Runs writes in a single transaction: one write to storage, all or nothing
    void transaction(const std::function<void()> &writes);

private:
    // A prepared statement with its values bound, or nullptr if the SQL failed
    sqlite3_stmt *prepare(const char *sql, const QVariantList &values = {}) const;
    // Runs a statement that returns no rows
    void exec(const char *sql, const QVariantList &values = {});
    void logError(const char *what) const;

    sqlite3 *m_db = nullptr;
};
