#include "core/details.h"
#include "core/database.h"
#include "core/diagnostics.h"
#include "core/session.h"

#include <QJsonDocument>
#include <QJsonObject>

Details::Details(Session *session, Database *database, QObject *parent)
    : QObject(parent)
    , m_session(session)
    , m_database(database)
{
}

void Details::loadBook(int bookId)
{
    // BookDetail (packages/types/src/book.ts). Quiet: the page already shows the list's
    // details, and offline it just shows less.
    m_session->download(QString("/books/%1").arg(bookId),
        [this, bookId](const QByteArray &data) {
            const QVariantMap details = QJsonDocument::fromJson(data).object().toVariantMap();
            m_database->saveBookDetails(bookId, details);

            m_recentBooks.removeIf([bookId](const auto &recent) { return recent.first == bookId; });
            m_recentBooks.append({bookId, details});
            if (m_recentBooks.size() > REMEMBERED_BOOKS)
                m_recentBooks.removeFirst();

            emit bookDetails(bookId, details);
        },
        [this, bookId](int status, const QString &message) {
            if (status != 0)
                diagnostics::log(QString("book %1 details: %2").arg(bookId).arg(message));
            emit bookDetails(bookId, m_database->bookDetails(bookId));
        });
}

void Details::saveDownloaded(int bookId)
{
    // Its details were fetched just before, to find its file, but couldn't be saved then
    if (const auto details = recentDetails(bookId))
        m_database->saveBookDetails(bookId, *details);
    else
        loadBook(bookId);
}

QVariantMap Details::latestBookDetails(int bookId) const
{
    if (const auto details = recentDetails(bookId))
        return *details;
    return m_database->bookDetails(bookId);
}

std::optional<QVariantMap> Details::recentDetails(int bookId) const
{
    for (const auto &[id, details] : std::as_const(m_recentBooks)) {
        if (id == bookId)
            return details;
    }
    return std::nullopt;
}

void Details::loadAuthor(int authorId)
{
    // Quiet: offline, the page shows what was saved
    m_session->download(QString("/authors/%1").arg(authorId),
        [this, authorId](const QByteArray &data) {
            const QVariantMap details = QJsonDocument::fromJson(data).object().toVariantMap();
            m_database->saveAuthorDetails(authorId, details);
            emit authorDetails(authorId, details);
        },
        [this, authorId](int status, const QString &message) {
            if (status != 0)
                diagnostics::log(QString("author %1 details: %2").arg(authorId).arg(message));
            emit authorDetails(authorId, m_database->authorDetails(authorId));
        });
}

void Details::updateSavedBooks(const QJsonArray &items)
{
    QList<QVariantMap> entries;
    for (const QJsonValue &item : items)
        entries.append(item.toObject().toVariantMap());

    int changed = 0;
    m_database->transaction([this, &entries, &changed]() { changed = m_database->updateBooks(entries); });
    if (changed > 0)
        emit savedBooksChanged();
}
