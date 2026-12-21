#pragma once

#include <QObject>
#include <QSet>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

class CollectionList;
class Database;
class Session;

// The user's favourite books. BookOrbit has no favourites, so they're the books of a
// collection of the user's with the system's name for them, "Favorites" in English. The app
// makes it for the first favourite, private and with a heart, and deletes it with the last
// one. One that was already there is used, but never deleted.
//
// Books don't say which collections they're in, so the collection's book ids are loaded
// once connected, and kept up with from the Collections list and the app's own changes.
class Favourites : public QObject
{
    Q_OBJECT
    // The collection, or -1 without one
    Q_PROPERTY(int collectionId READ collectionId NOTIFY changed)
    // Bumped when the favourites change, for bindings that call hasAny()
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    Favourites(Session *session, Database *database, CollectionList *collections, QObject *parent = nullptr);

    int collectionId() const { return m_collection.isEmpty() ? -1 : m_collection.value("id").toInt(); }
    int revision() const { return m_revision; }

    // Whether any of these books is a favourite, for a row's editions
    Q_INVOKABLE bool hasAny(const QVariantList &bookIds) const;
    // Removes all of these books if any is a favourite, or else adds bookId. Online only,
    // and ignored while an earlier change is on its way.
    Q_INVOKABLE void toggle(const QVariantList &bookIds, int bookId);

    // Loads them from the server
    void load();
    // Forgets them when the session ends
    void clear();

signals:
    void changed();
    // A book couldn't be added. CollectionList says when one couldn't be removed.
    void addFailed(const QString &message);

private:
    static QString collectionName();
    // The favourites among these collections, or empty. The one the app made counts whatever
    // its name, which depends on the system's language.
    QVariantMap findIn(const QList<QVariantMap> &collections) const;
    // The id of the collection the app made for this user, or -1
    int madeId() const;
    void saveMadeId(int id);
    // Changes which collection is the favourites; empty for none
    void use(const QVariantMap &collection);
    void setBooks(const QVariantList &bookIds);
    void loadBooks(int page, const QVariantList &found, int generation);
    // The Collections list loaded
    void collectionsListed(const QList<QVariantMap> &collections);
    void fetchCollections(std::function<void(const QList<QVariantMap> &)> then,
                          std::function<void(int status, const QString &message)> onError);

    // Adds a book, making the collection if the server has none
    void addToFoundOrNew(int bookId);
    // With findAgain, looks for the collection again if it's gone from the server
    void addBook(int bookId, bool findAgain);
    void failAdding(const QString &message);

    Session *m_session;
    Database *m_database;
    CollectionList *m_collections;
    QVariantMap m_collection;
    QSet<int> m_bookIds;
    int m_revision = 0;
    // Bumped to drop the replies of an earlier load
    int m_generation = 0;
    bool m_changing = false;
};
