#pragma once

#include "core/grouplist.h"

#include <QJsonDocument>
#include <functional>

// The user's collections: {id, name, bookCount, covers (the last two added books with
// covers), authors (by surname), formats}. All but the name come from looking up a
// collection's books, a collection to a request; bookCount then counts linked editions as
// one book, as the server's workCount does before then.
class CollectionList : public GroupList
{
    Q_OBJECT

public:
    CollectionList(Session *session, Database *database, Details *details, GroupDetails *groupDetails,
                   QObject *parent = nullptr);

    // Whether a listed collection is the user's own, so can be changed
    Q_INVOKABLE bool isOwn(int collectionId) const;

    // Change the user's own collections on the server, online only. Each ends in
    // changeDone() or changeFailed(), with its name: "create", "rename", "remove", "addBook"
    // or "removeBooks". The list isn't loaded again, as it may not be on screen.
    Q_INVOKABLE void create(const QString &name);
    Q_INVOKABLE void rename(int collectionId, const QString &name);
    // Its books stay in the library
    Q_INVOKABLE void remove(int collectionId);
    // One edition of a book, and all those a row stands for
    Q_INVOKABLE void addBook(const QVariantMap &collection, int bookId);
    Q_INVOKABLE void removeBooks(int collectionId, const QVariantList &bookIds);

    // A collection to delete when its last book is removed, or -1. Losing it then ends in
    // changeDone("remove") rather than "removeBooks".
    void setDeletedWhenEmpty(int collectionId) { m_deletedWhenEmpty = collectionId; }
    // Saves a book the server has added to a collection, then changeDone("addBook") if told to
    void bookAdded(const QVariantMap &collection, int bookId, bool announced = true);
    // removeBooks(), calling onFailed instead of changeFailed()
    void takeOut(int collectionId, const QVariantList &bookIds, std::function<void()> onDone,
                 std::function<void(int status, const QString &message)> onFailed);

    // The favourites' books, with changes the server doesn't have yet, to show offline
    void setFavourites(int collectionId, const QVariantList &bookIds);

    // Asks for the user's own collections to add a book to, by name, as choicesFound() with
    // hasBook set on those with any of these records, or choicesFailed(). A new call drops
    // the last one's answer.
    Q_INVOKABLE void findChoices(const QVariantList &bookIds);

signals:
    // collection is as the server has it now, or just its id once deleted
    void changeDone(const QString &change, const QVariantMap &collection);
    // status is the server's (409 for a name already used), or 0 without a reply
    void changeFailed(const QString &change, int status, const QString &message);
    void choicesFound(const QVariantList &collections);
    void choicesFailed(const QString &message);
    // The server's collections arrived
    void listed(const QList<QVariantMap> &collections);
    // A collection's book ids were saved, newest first
    void booksSaved(int collectionId, const QVariantList &bookIds);

protected:
    void loadPage(int page, int generation) override;
    // The saved collections with local books, counting only those
    void showLocal() override;
    void lookUp(const QList<int> &ids, int generation) override;
    bool lookUpAlone() const override { return true; }
    // A collection's books may be in any library
    bool inLibraries() const override { return false; }

private:
    // Calls onDone with the reply before changeDone(). collectionId is -1 for a new one.
    void sendChange(const QString &change, int collectionId, const QByteArray &method, const QString &path,
                    const QJsonDocument &body = {},
                    std::function<void(const QVariantMap &reply)> onDone = {});
    // Looks up a collection's books from page onwards, for its covers, authors, formats,
    // count and book ids
    void lookUpCollection(int collectionId, int page, int generation);

    int m_favouritesId = -1;
    QVariantList m_favouriteIds;
    // Bumped by findChoices(), so an earlier call's answer is dropped
    int m_choicesAsked = 0;
    int m_deletedWhenEmpty = -1;
};

// The series: {id, name, bookCount, covers (first two books), authors, formats,
// lastAddedAt, readProgress (0 to 1)}. bookCount counts linked editions once (the server's
// workCount, then the lookup's). Formats and cover versions come from looking up a series'
// books, a few series to a request.
class SeriesList : public GroupList
{
    Q_OBJECT

public:
    SeriesList(Session *session, Database *database, Details *details, GroupDetails *groupDetails,
               QObject *parent = nullptr);

protected:
    void loadPage(int page, int generation) override;
    void showLocal() override;
    void lookUp(const QList<int> &ids, int generation) override;
    // Its series, those by the author if there is one
    QStringList groupsOf(const QVariantMap &book) const override;

    // The author whose series these are, or empty for all
    QString m_author;
};

// One author's series, in rows like SeriesList's
class AuthorSeriesList : public SeriesList
{
    Q_OBJECT

public:
    AuthorSeriesList(Session *session, Database *database, Details *details, GroupDetails *groupDetails,
                     QObject *parent = nullptr);

    // Fills the list with the series containing books by author
    Q_INVOKABLE void show(const QString &author);
};

// The authors: {kind: "author", id, name, sortName ("Martin, George R.R."),
// bookCount, photo (imageUrl, or ""), lastAddedAt, formats, seriesCount (-1 until their
// books are looked up), bookSeries}. Formats, counts and series come from looking up an
// author's books, a few authors to a request.
class AuthorList : public GroupList
{
    Q_OBJECT

public:
    AuthorList(Session *session, Database *database, Details *details, GroupDetails *groupDetails,
               QObject *parent = nullptr);

    // The author's unfiltered row, or empty if not listed
    Q_INVOKABLE QVariantMap row(int authorId) const;

protected:
    void loadPage(int page, int generation) override;
    void showLocal() override;
    void lookUp(const QList<int> &ids, int generation) override;
    QStringList groupsOf(const QVariantMap &book) const override;
};
