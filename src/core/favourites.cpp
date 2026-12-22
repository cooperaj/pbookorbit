#include "core/favourites.h"
#include "core/bookrecords.h"
#include "core/database.h"
#include "core/diagnostics.h"
#include "core/grouplists.h"
#include "core/session.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <utility>

// The server, username and id of the collection the app made
static const QString MADE_SETTING = "favouritesMade";
// The server, username and waiting changes, each a book id after + or -
static const QString CHANGES_SETTING = "favouriteChanges";
static const QString COLLECTION_ICON = "Heart";
static const int PAGE_SIZE = 200;

Favourites::Favourites(Session *session, Database *database, CollectionList *collections, QObject *parent)
    : QObject(parent)
    , m_session(session)
    , m_database(database)
    , m_collections(collections)
{
    connect(collections, &CollectionList::listed, this, &Favourites::collectionsListed);
    connect(collections, &CollectionList::booksSaved, this, [this](int id, const QVariantList &bookIds) {
        if (id != collectionId())
            return;
        m_generation++;
        setBooks(bookIds);
        loadDone();
    });
    connect(collections, &CollectionList::changeDone, this, [this](const QString &change, const QVariantMap &collection) {
        if (change == "remove" && collection.value("id").toInt() == collectionId())
            use({});
        else if ((change == "create" || change == "rename") && m_collection.isEmpty())
            use(findIn({collection}));
    });
    connect(collections, &CollectionList::changeFailed, this, [this](const QString &, int status) {
        // Perhaps the collection is gone
        if (status == 404)
            load();
    });

    // As saved, until they load
    if (session->signedIn()) {
        readChanges();
        QList<QVariantMap> saved;
        for (const Database::Collection &collection : database->collections())
            saved.append(collection.entry);
        use(findIn(saved));
        showBooks();
    }
}

QString Favourites::collectionName()
{
    return tr("Favorites", "@Favorites");
}

bool Favourites::hasAny(const QVariantList &bookIds) const
{
    for (const QVariant &id : bookIds) {
        if (m_bookIds.contains(id.toInt()))
            return true;
    }
    return false;
}

void Favourites::toggle(const QVariantList &bookIds, int bookId)
{
    if (hasAny(bookIds)) {
        const QVariantList favourites = m_bookIds;
        for (const QVariant &id : bookIds) {
            if (favourites.contains(id.toInt()))
                change(id.toInt(), false);
        }
    } else {
        change(bookId, true);
    }
    saveChanges();
    showBooks();
    if (m_session->online() && !m_loaded && !m_loading)
        load();
    else
        sendNext();
}

void Favourites::load()
{
    const int generation = ++m_generation;
    m_loading = true;
    m_loaded = false;
    m_failed.clear();
    readChanges();
    fetchCollections([this, generation](const QList<QVariantMap> &collections) {
        if (generation != m_generation)
            return;
        use(findIn(collections));
        if (m_collection.value("bookCount").toInt() > 0) {
            loadBooks(0, {}, m_generation);
        } else {
            setBooks({});
            loadDone();
        }
    }, [this, generation](int status, const QString &message) {
        diagnostics::log(QString("favourites: %1 (%2)").arg(message).arg(status));
        if (generation == m_generation)
            loadDone(false);
    });
}

void Favourites::loadDone(bool loaded)
{
    m_loading = false;
    m_loaded = loaded;
    sendNext();
}

void Favourites::clear()
{
    m_generation++;
    // The waiting ones stay saved, for when the user signs in again
    m_changes.clear();
    m_sending.clear();
    m_changedOnline.clear();
    m_loading = false;
    m_loaded = false;
    use({});
    showBooks();
}

void Favourites::readChanges()
{
    m_changes.clear();
    const QStringList saved = m_database->list(CHANGES_SETTING);
    if (saved.value(0) != m_session->serverUrl() || saved.value(1) != m_session->username())
        return;
    for (const QString &change : saved.mid(2))
        m_changes.append({change.mid(1).toInt(), change.startsWith('+')});
}

void Favourites::saveChanges()
{
    if (m_changes.isEmpty()) {
        m_database->remove(CHANGES_SETTING);
        return;
    }
    QStringList saved{m_session->serverUrl(), m_session->username()};
    for (const Change &change : std::as_const(m_changes))
        saved.append((change.favourite ? "+" : "-") + QString::number(change.bookId));
    m_database->setList(CHANGES_SETTING, saved);
}

void Favourites::change(int bookId, bool favourite)
{
    dropChange(bookId, !favourite);
    // Undoing one that wasn't sent leaves nothing to send
    if (m_sending.contains(bookId) || m_serverBookIds.contains(bookId) != favourite)
        m_changes.append({bookId, favourite});
    m_failed.remove(bookId);
    if (m_session->online())
        m_changedOnline.insert(bookId);
}

void Favourites::dropChange(int bookId, bool favourite)
{
    m_changes.erase(std::remove_if(m_changes.begin(), m_changes.end(), [=](const Change &change) {
        return change.bookId == bookId && change.favourite == favourite;
    }), m_changes.end());
}

void Favourites::sendNext()
{
    if (!m_loaded || !m_sending.isEmpty() || !m_session->online())
        return;

    QList<int> removed;
    for (const Change &change : std::as_const(m_changes)) {
        if (m_failed.contains(change.bookId))
            continue;
        if (!change.favourite) {
            removed.append(change.bookId);
            continue;
        }
        m_sending = {change.bookId};
        if (m_collection.isEmpty())
            addToFoundOrNew(change.bookId);
        else
            addBook(change.bookId, true);
        return;
    }
    if (removed.isEmpty())
        return;

    m_sending = QSet<int>(removed.begin(), removed.end());
    if (m_collection.isEmpty()) {
        changeSent(removed, false);
        return;
    }
    QVariantList bookIds;
    for (int id : std::as_const(removed))
        bookIds.append(id);
    m_collections->takeOut(collectionId(), bookIds,
        [this, removed]() { changeSent(removed, false); },
        [this, removed](int status, const QString &message) {
            changeRefused(removed, false, status, message);
            // Perhaps the collection is gone
            if (status == 404)
                load();
        });
}

void Favourites::changeSent(const QList<int> &bookIds, bool favourite)
{
    // The session can end meanwhile
    if (m_sending.isEmpty())
        return;
    m_sending.clear();
    for (int id : bookIds) {
        dropChange(id, favourite);
        m_changedOnline.remove(id);
    }
    saveChanges();
    showBooks();
    sendNext();
}

void Favourites::changeRefused(const QList<int> &bookIds, bool favourite, int status, const QString &message)
{
    if (m_sending.isEmpty())
        return;
    diagnostics::log(QString("favourite change: %1 (%2)").arg(message).arg(status));
    m_sending.clear();

    bool tell = false;
    for (int id : bookIds) {
        const bool changedOnline = m_changedOnline.remove(id);
        // Without a reply it waits for the next connection
        if (status == 0)
            continue;
        // The book is gone, or no longer the user's to see
        const bool lost = status == 403 || status == 404;
        if (changedOnline || lost)
            dropChange(id, favourite);
        else
            m_failed.insert(id);
        tell = tell || changedOnline;
    }
    saveChanges();
    showBooks();
    if (tell)
        emit changeFailed(message);
    if (status != 0)
        sendNext();
}

QVariantMap Favourites::findIn(const QList<QVariantMap> &collections) const
{
    const int made = madeId();
    QVariantMap named;
    for (const QVariantMap &collection : collections) {
        if (!collection.value("isOwner").toBool())
            continue;
        if (collection.value("id").toInt() == made)
            return collection;
        if (named.isEmpty() && collection.value("name").toString().compare(collectionName(), Qt::CaseInsensitive) == 0)
            named = collection;
    }
    return named;
}

int Favourites::madeId() const
{
    // Ids are only a server's own
    const QStringList made = m_database->list(MADE_SETTING);
    return made.size() == 3 && made.at(0) == m_session->serverUrl() && made.at(1) == m_session->username()
               ? made.at(2).toInt() : -1;
}

void Favourites::saveMadeId(int id)
{
    m_database->setList(MADE_SETTING, {m_session->serverUrl(), m_session->username(), QString::number(id)});
}

void Favourites::use(const QVariantMap &collection)
{
    const int previous = collectionId();
    m_collection = collection;
    const int id = collectionId();
    m_collections->setDeletedWhenEmpty(id == madeId() ? id : -1);
    if (id == previous)
        return;

    m_generation++;
    m_loading = false;
    m_serverBookIds = id >= 0 ? m_database->collectionBookIds(id) : QVariantList();
    showBooks(true);
}

void Favourites::setBooks(const QVariantList &bookIds)
{
    m_serverBookIds = bookIds;
    const int waiting = m_changes.size();
    m_changes.erase(std::remove_if(m_changes.begin(), m_changes.end(), [this](const Change &change) {
        return !m_sending.contains(change.bookId) && m_serverBookIds.contains(change.bookId) == change.favourite;
    }), m_changes.end());
    if (m_changes.size() != waiting)
        saveChanges();
    showBooks();
}

void Favourites::showBooks(bool otherCollection)
{
    QVariantList bookIds = m_serverBookIds;
    for (const Change &change : std::as_const(m_changes)) {
        bookIds.removeAll(change.bookId);
        if (change.favourite)
            bookIds.prepend(change.bookId);
    }
    if (bookIds == m_bookIds && !otherCollection)
        return;
    m_bookIds = bookIds;
    m_revision++;
    emit booksChanged(collectionId(), m_bookIds);
    emit changed();
}

void Favourites::loadBooks(int page, const QVariantList &found, int generation)
{
    m_loading = true;
    // Newest first, as CollectionList saves them
    const QJsonObject query{
        {"sort", QJsonArray{QJsonObject{{"field", "collectionOrder"}, {"dir", "desc"}}}},
        {"pagination", QJsonObject{{"page", page}, {"size", PAGE_SIZE}}},
    };
    m_session->request("POST", QString("/collections/%1/books/query").arg(collectionId()), QJsonDocument(query),
        [this, page, found, generation](const QByteArray &data) {
            if (generation != m_generation)
                return;
            const QJsonObject result = QJsonDocument::fromJson(data).object();
            QVariantList bookIds = found;
            for (const QJsonValue &book : result.value("items").toArray())
                bookIds.append(book.toObject().value("id").toInt());
            if (bookrecords::morePages(page, PAGE_SIZE, result)) {
                loadBooks(page + 1, bookIds, generation);
                return;
            }

            m_database->transaction([&]() {
                m_database->addCollection(m_collection);
                m_database->saveCollectionBooks(collectionId(), bookIds);
            });
            setBooks(bookIds);
            loadDone();
        },
        [this, generation](int status, const QString &message) {
            diagnostics::log(QString("favourite books: %1 (%2)").arg(message).arg(status));
            if (generation == m_generation)
                loadDone(false);
        });
}

void Favourites::collectionsListed(const QList<QVariantMap> &collections)
{
    const int previous = collectionId();
    use(findIn(collections));
    if (m_collection.value("bookCount").toInt() == 0) {
        setBooks({});
        loadDone();
    }
    else if (collectionId() != previous)
        loadBooks(0, {}, m_generation);
    // Otherwise the list looks up its books when its row is in view
}

void Favourites::fetchCollections(std::function<void(const QList<QVariantMap> &)> then,
                                  std::function<void(int, const QString &)> onError)
{
    m_session->request("GET", "/collections", QJsonDocument(), [then](const QByteArray &data) {
        QList<QVariantMap> collections;
        for (const QJsonValue &value : QJsonDocument::fromJson(data).array())
            collections.append(value.toObject().toVariantMap());
        then(collections);
    }, onError);
}

void Favourites::addToFoundOrNew(int bookId)
{
    const auto onError = [this, bookId](int status, const QString &message) {
        changeRefused({bookId}, true, status, message);
    };

    // Perhaps made since, on another device
    fetchCollections([this, bookId, onError](const QList<QVariantMap> &collections) {
        const QVariantMap found = findIn(collections);
        if (!found.isEmpty()) {
            use(found);
            addBook(bookId, false);
            return;
        }

        const QJsonObject collection{{"name", collectionName()}, {"icon", COLLECTION_ICON}, {"isPublic", false}};
        m_session->request("POST", "/collections", QJsonDocument(collection), [this, bookId](const QByteArray &data) {
            const QVariantMap made = QJsonDocument::fromJson(data).object().toVariantMap();
            saveMadeId(made.value("id").toInt());
            use(made);
            addBook(bookId, false);
        }, onError);
    }, onError);
}

void Favourites::addBook(int bookId, bool findAgain)
{
    m_session->request("POST", QString("/collections/%1/books").arg(collectionId()),
        QJsonDocument(QJsonObject{{"bookIds", QJsonArray{bookId}}}),
        [this, bookId, findAgain](const QByteArray &) {
            if (m_sending.isEmpty())
                return;
            const bool more = std::any_of(m_changes.cbegin(), m_changes.cend(), [this, bookId](const Change &change) {
                return change.bookId != bookId && !m_failed.contains(change.bookId);
            });
            // The lists needn't load until the last one
            m_collections->bookAdded(m_collection, bookId, !more);
            // One just found can have other books, to know before the next change
            if (!findAgain && collectionId() != madeId())
                load();
            changeSent({bookId}, true);
        },
        [this, bookId, findAgain](int status, const QString &message) {
            if (status == 404 && findAgain) {
                use({});
                addToFoundOrNew(bookId);
            } else {
                changeRefused({bookId}, true, status, message);
            }
        });
}
