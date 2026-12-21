#pragma once

#include <QJsonArray>
#include <QList>
#include <QObject>
#include <QPair>
#include <QVariantMap>
#include <optional>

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
    // A book's details as fetched this session, if they're remembered
    std::optional<QVariantMap> recentDetails(int bookId) const;

    Session *m_session;
    Database *m_database;
    // The last books' details fetched by loadBook(), by id, the oldest first, at most
    // REMEMBERED_BOOKS
    static constexpr int REMEMBERED_BOOKS = 10;
    QList<QPair<int, QVariantMap>> m_recentBooks;
};
