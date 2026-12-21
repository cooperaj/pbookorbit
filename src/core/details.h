#pragma once

#include <QJsonArray>
#include <QList>
#include <QPair>
#include <QObject>
#include <QVariantMap>

class Database;
class Session;

// Books' and authors' full details, saved for offline, and the saved books' list entries
class Details : public QObject
{
    Q_OBJECT

public:
    Details(Session *session, Database *database, QObject *parent = nullptr);

    // Fetches a book's full details and emits bookDetails(), with the saved ones (or none)
    // on failure. Saved for books with saved list entries, i.e. on the device.
    Q_INVOKABLE void loadBook(int bookId);
    // Saves the details of a book just downloaded: those fetched this session, else fetched
    // now (see loadBook)
    void saveDownloaded(int bookId);
    // A book's details: as last fetched this session, if among the last few, else as saved,
    // else none
    QVariantMap latestBookDetails(int bookId) const;
    // Fetches an author's details and emits authorDetails(), with the saved ones (or none)
    // on failure
    Q_INVOKABLE void loadAuthor(int authorId);

    // Updates the saved entries of any of these books, as a list gave them (see
    // Database::updateBooks)
    void updateSavedBooks(const QJsonArray &items);

signals:
    void bookDetails(int bookId, const QVariantMap &details);
    void authorDetails(int authorId, const QVariantMap &details);
    // Saved books' list entries were updated from the server
    void savedBooksChanged();

private:
    // Books' details remembered from loadBook(), for saveDownloaded() and latestBookDetails(), at most
    // this many
    static constexpr int REMEMBERED_BOOKS = 10;

    Session *m_session;
    Database *m_database;
    // The last books' details fetched, by id, the oldest first
    QList<QPair<int, QVariantMap>> m_recentBooks;
};
