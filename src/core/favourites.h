#pragma once

#include <QList>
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
//
// A change shows at once and waits to be sent, until back online if need be. Waiting changes
// are saved, so they outlast the app.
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
    // Removes all of these books if any is a favourite, or else adds bookId
    Q_INVOKABLE void toggle(const QVariantList &bookIds, int bookId);

    // The favourites with the waiting changes, newest first
    QVariantList bookIds() const { return m_bookIds; }

    // Loads them from the server, then sends the waiting changes
    void load();
    // Forgets them when the session ends
    void clear();

signals:
    // Just before changed(), for the lists. QML's handlers for a signal run before C++'s.
    void booksChanged(int collectionId, const QVariantList &bookIds);
    void changed();
    // The server refused a change made while online, so it's undone
    void changeFailed(const QString &message);

private:
    struct Change {
        int bookId;
        bool favourite;
    };

    static QString collectionName();
    // The favourites among these collections, or empty. The one the app made counts whatever
    // its name, which depends on the system's language.
    QVariantMap findIn(const QList<QVariantMap> &collections) const;
    // The id of the collection the app made for this user, or -1
    int madeId() const;
    void saveMadeId(int id);
    // Changes which collection is the favourites; empty for none
    void use(const QVariantMap &collection);
    // The server's books, newest first. Changes it already has needn't be sent.
    void setBooks(const QVariantList &bookIds);
    // Shows the server's books with the waiting changes
    void showBooks(bool otherCollection = false);

    void readChanges();
    void saveChanges();
    void change(int bookId, bool favourite);
    void dropChange(int bookId, bool favourite);
    // Sends the next waiting change, once loaded and with none on its way. Books are added one
    // to a request, as the server refuses them all if one is gone. Removing them comes last,
    // so the collection isn't deleted and made again.
    void sendNext();
    void changeSent(const QList<int> &bookIds, bool favourite);
    void changeRefused(const QList<int> &bookIds, bool favourite, int status, const QString &message);

    void loadDone(bool loaded = true);
    void loadBooks(int page, const QVariantList &found, int generation);
    // The Collections list loaded
    void collectionsListed(const QList<QVariantMap> &collections);
    void fetchCollections(std::function<void(const QList<QVariantMap> &)> then,
                          std::function<void(int status, const QString &message)> onError);

    // Adds a book, making the collection if the server has none
    void addToFoundOrNew(int bookId);
    // With findAgain, looks for the collection again if it's gone from the server
    void addBook(int bookId, bool findAgain);

    Session *m_session;
    Database *m_database;
    CollectionList *m_collections;
    QVariantMap m_collection;
    QVariantList m_serverBookIds;
    QVariantList m_bookIds;
    // Waiting to be sent, oldest first and one to a book
    QList<Change> m_changes;
    // The books of the request on its way
    QSet<int> m_sending;
    // Changed while online, so the user is told if it fails
    QSet<int> m_changedOnline;
    // Not tried again until the next load
    QSet<int> m_failed;
    int m_revision = 0;
    // Bumped to drop the replies of an earlier load
    int m_generation = 0;
    bool m_loading = false;
    // Nothing is sent until they load. A proxy can answer 404 for a server that's down, which
    // would look like the books had gone.
    bool m_loaded = false;
};
