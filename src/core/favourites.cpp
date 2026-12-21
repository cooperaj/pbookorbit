#include "core/favourites.h"
#include "core/bookrecords.h"
#include "core/database.h"
#include "core/diagnostics.h"
#include "core/grouplists.h"
#include "core/session.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

// The server, username and id of the collection the app made
static const QString MADE_SETTING = "favouritesMade";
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
    });
    connect(collections, &CollectionList::changeDone, this, [this](const QString &change, const QVariantMap &collection) {
        m_changing = false;
        if (change == "remove" && collection.value("id").toInt() == collectionId())
            use({});
        else if ((change == "create" || change == "rename") && m_collection.isEmpty())
            use(findIn({collection}));
    });
    connect(collections, &CollectionList::changeFailed, this, [this](const QString &, int status) {
        m_changing = false;
        // Perhaps the collection is gone
        if (status == 404)
            load();
    });

    // As saved, until they load
    if (session->signedIn()) {
        QList<QVariantMap> saved;
        for (const Database::Collection &collection : database->collections())
            saved.append(collection.entry);
        use(findIn(saved));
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
    if (m_changing || !m_session->online())
        return;
    m_changing = true;
    if (hasAny(bookIds))
        m_collections->removeBooks(collectionId(), bookIds);
    else if (m_collection.isEmpty())
        addToFoundOrNew(bookId);
    else
        addBook(bookId, true);
}

void Favourites::load()
{
    const int generation = ++m_generation;
    fetchCollections([this, generation](const QList<QVariantMap> &collections) {
        if (generation != m_generation)
            return;
        use(findIn(collections));
        if (m_collection.value("bookCount").toInt() > 0)
            loadBooks(0, {}, m_generation);
        else
            setBooks({});
    }, [](int status, const QString &message) {
        diagnostics::log(QString("favourites: %1 (%2)").arg(message).arg(status));
    });
}

void Favourites::clear()
{
    m_generation++;
    m_changing = false;
    use({});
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
    m_bookIds.clear();
    if (id >= 0) {
        for (const QVariant &bookId : m_database->collectionBookIds(id))
            m_bookIds.insert(bookId.toInt());
    }
    m_revision++;
    emit changed();
}

void Favourites::setBooks(const QVariantList &bookIds)
{
    QSet<int> ids;
    for (const QVariant &id : bookIds)
        ids.insert(id.toInt());
    if (ids == m_bookIds)
        return;
    m_bookIds = ids;
    m_revision++;
    emit changed();
}

void Favourites::loadBooks(int page, const QVariantList &found, int generation)
{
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
        },
        [](int status, const QString &message) {
            diagnostics::log(QString("favourite books: %1 (%2)").arg(message).arg(status));
        });
}

void Favourites::collectionsListed(const QList<QVariantMap> &collections)
{
    const int previous = collectionId();
    use(findIn(collections));
    if (m_collection.value("bookCount").toInt() == 0)
        setBooks({});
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
    const auto onError = [this](int, const QString &message) { failAdding(message); };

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
            m_changing = false;
            m_collections->bookAdded(m_collection, bookId);
            // One just found can have other books
            if (!findAgain && collectionId() != madeId())
                load();
        },
        [this, bookId, findAgain](int status, const QString &message) {
            if (status == 404 && findAgain) {
                use({});
                addToFoundOrNew(bookId);
            } else {
                failAdding(message);
            }
        });
}

void Favourites::failAdding(const QString &message)
{
    m_changing = false;
    emit addFailed(message);
}
