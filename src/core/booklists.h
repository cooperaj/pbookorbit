#pragma once

#include "core/pagedbooklist.h"

// The library's books
class LibraryBooks : public PagedBookList
{
    Q_OBJECT

public:
    LibraryBooks(Session *session, Database *database, Details *details, QObject *parent = nullptr);

    // Sets the list's sort and filter, and reloads it. The sort is saved for next time.
    //   sortField   addedAt, title, author or lastReadAt
    //   descending  Z to A, or newest first
    //   formats     only books in these formats; empty for all
    //   localOnly   list the local books instead of asking the server, so it works offline
    //   reload      reload it now; otherwise the next reload() uses them
    Q_INVOKABLE void setQuery(const QString &sortField, bool descending, const QStringList &formats,
                              bool localOnly = false, bool reload = true);
    // Reloads it from page one
    void reload() { refresh(); }
    // The sort last set, or title A to Z: {field, descending}
    Q_INVOKABLE QVariantMap savedSort() const;

protected:
    // Those in the session's library
    QVariantList localBooks() const override;
};

// Books matching a search of titles, authors and series, in a library or every library,
// sorted and filtered like the library (see LibraryBooks::setQuery). Local books only
// searches the downloaded books, as does offline.
class SearchResults : public PagedBookList
{
    Q_OBJECT

public:
    using PagedBookList::PagedBookList;

    // Searches for text. Text shorter than RecentSearches::MIN_LENGTH clears the results.
    Q_INVOKABLE void find(const QString &text);
    // Sets the sort, filter and library (-1 for every library), and searches again
    Q_INVOKABLE void setQuery(const QString &sortField, bool descending, const QStringList &formats,
                              bool localOnly, int libraryId);
    // Kept for the next search offline, leaving the results as they are
    void setLocalBooks(const QVariantList &books) override { m_localBooks = books; }

protected:
    void setPaths() override;
    QVariantList localBooks() const override;
    bool sectioned() const override { return false; }

private:
    // The local books matching the text
    void findLocalBooks(const QString &text);

    QString m_text;
    int m_libraryId = -1;
};

// The books of some authors, a series or a collection, or a book's editions
class BooksOf : public PagedBookList
{
    Q_OBJECT

public:
    using PagedBookList::PagedBookList;

    // Fills the list with the books of some authors (field "author", values are names), a
    // series ("series", its name) or a collection ("collection", its id). Authors' and
    // series' books are those in libraryId, or in every library for -1; a collection's may
    // be in any. Sorting and filtering work as in LibraryBooks::setQuery(), plus
    // "seriesIndex" (series order, with a section per number) and, for collections,
    // "collectionOrder" (order added). Existing rows stay until the new ones arrive.
    //
    // Field "editions" lists a book's editions (values is its id), as Book info shows them:
    // from its latest details, with no request, in BookOrbit's order whatever the sort. It
    // shows those in libraryId (every library offline) and in the formats, and with localOnly
    // only those on the device. See bookrecords::editionRow() for each row.
    Q_INVOKABLE void show(const QString &field, const QStringList &values, const QString &sortField,
                          bool descending, const QStringList &formats = {}, bool localOnly = false,
                          int libraryId = -1);

    // The favourites' books, with changes the server doesn't have yet (see Favourites)
    void setFavourites(int collectionId, const QVariantList &bookIds);

    // Lists the editions again, for an editions list
    void setLocalBooks(const QVariantList &books) override;

protected:
    void setPaths() override;
    QVariantList localBooks() const override;
    QString sortKey(const QVariantMap &book, const QString &field) const override;
    void cacheSaved() override;

private:
    // Lists the book's editions (see show())
    void showEditions();

    QString m_field;
    QStringList m_values;
    int m_libraryId = -1;
    // For a collection, its book ids as its lookup saved them, newest first
    QVariantList m_collectionIds;
    int m_favouritesId = -1;
    QVariantList m_favouriteIds;
};
