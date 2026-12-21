#include "core/booklists.h"
#include "core/bookrecords.h"
#include "core/database.h"
#include "core/details.h"
#include "core/recentsearches.h"
#include "core/session.h"

#include <QJsonDocument>
#include <algorithm>

using namespace bookrecords;

// Books-of lists kept in the list cache, the most recently loaded
static const int CACHED_BOOKS_OF = 20;

LibraryBooks::LibraryBooks(Session *session, Database *database, Details *details, QObject *parent)
    : PagedBookList(session, database, details, parent)
{
    // Each library's books are cached apart, under the one last used until the libraries
    // are fetched
    const auto nameCache = [this]() {
        const int libraryId = m_session->libraryIdOrSaved();
        m_cacheName = libraryId >= 0 ? QString("library:%1").arg(libraryId) : QString();
    };
    nameCache();
    connect(session, &Session::libraryIdChanged, this, nameCache);

    const QString sortField = m_database->text("librarySort");
    if (!sortField.isEmpty()) {
        m_sortField = sortField;
        m_sortDescending = m_database->flag("librarySortDescending");
    }
}

QVariantMap LibraryBooks::savedSort() const
{
    return {{"field", m_sortField}, {"descending", m_sortDescending}};
}

void LibraryBooks::setQuery(const QString &sortField, bool descending, const QStringList &formats,
                            bool localOnly, bool reload)
{
    if (sortField != m_sortField || descending != m_sortDescending) {
        m_database->setText("librarySort", sortField);
        m_database->setFlag("librarySortDescending", descending);
    }
    setSortAndFilter(sortField, descending, formats, localOnly);
    if (reload)
        refresh();
}

QVariantList LibraryBooks::localBooks() const
{
    return localBooksIn(m_session->libraryIdOrSaved());
}

void SearchResults::setPaths()
{
    setLibraryPaths(m_session->libraryToQuery(m_libraryId));
}

QVariantList SearchResults::localBooks() const
{
    return localBooksIn(m_libraryId);
}

void SearchResults::setQuery(const QString &sortField, bool descending, const QStringList &formats,
                             bool localOnly, int libraryId)
{
    setSortAndFilter(sortField, descending, formats, localOnly);
    m_libraryId = libraryId;
    find(m_text);
}

void SearchResults::find(const QString &text)
{
    restartPages();
    m_text = text.trimmed();
    if (m_text.length() < RecentSearches::MIN_LENGTH) {
        m_listGeneration = m_queryGeneration;
        m_total = 0;
        m_model.reset(0);
        emit changed();
        return;
    }
    if (m_onlyListed || !m_session->online()) {
        findLocalBooks(m_text);
        return;
    }

    emit changed();   // total is -1 until the results arrive
    const int generation = m_queryGeneration;
    withLibrary([this, generation]() {
        if (generation != m_queryGeneration)
            return;
        // Same as BookOrbit's web client: the text as q, with the list's sort and filter
        setPaths();
        m_query = bookQuery();
        m_query.insert("q", m_text);
        loadPage(0);
    });
}

void SearchResults::findLocalBooks(const QString &text)
{
    // Books with every word of the text in their title, an author or a series, ignoring
    // case and punctuation
    QStringList wanted;
    for (const QString &word : words(text))
        wanted.append(looseText(word));
    m_onlyBooks.clear();
    for (const QVariant &value : localBooks()) {
        const QVariantMap book = value.toMap();
        QStringList fields{looseText(book.value("title").toString())};
        for (const QString &author : book.value("authors").toStringList())
            fields.append(looseText(author));
        for (const QString &series : seriesNames(book))
            fields.append(looseText(series));
        const bool matches = std::all_of(wanted.cbegin(), wanted.cend(), [&fields](const QString &word) {
            return std::any_of(fields.cbegin(), fields.cend(), [&word](const QString &field) {
                return field.contains(word);
            });
        });
        if (matches)
            m_onlyBooks.append(book);
    }

    showListedBooks();
}

void BooksOf::show(const QString &field, const QStringList &values, const QString &sortField,
                   bool descending, const QStringList &formats, bool localOnly, int libraryId)
{
    if (field == "collection")
        libraryId = -1;
    // Different books: clear the old rows. A new sort or filter of the same books keeps
    // them until the new rows arrive.
    if (field != m_field || values != m_values || libraryId != m_libraryId)
        clearRows();
    m_field = field;
    m_values = values;
    m_libraryId = libraryId;
    if (field == "editions") {
        // Never cached: they come from details already in hand
        m_cacheName.clear();
        setSortAndFilter(sortField, descending, formats, localOnly);
        restartPages();
        showEditions();
        return;
    }
    m_cacheName = "booksOf:" + field + ":" + QJsonDocument(QJsonArray::fromStringList(values)).toJson(QJsonDocument::Compact);
    if (libraryId >= 0)
        m_cacheName += QString(":%1").arg(libraryId);

    m_collectionIds.clear();
    if (field == "collection") {
        const int collectionId = values.value(0).toInt();
        // As saved by the last lookup, since a row only has them once looked up
        m_collectionIds = m_database->collectionBookIds(collectionId);
        const QString path = QString("/collections/%1/books").arg(collectionId);
        m_path = path + "/query";
        m_jumpPath = path + "/jump-buckets";
        m_rules = QJsonArray();
        // A collection's books can be in any library, and so can their editions
        m_rowLibrary = -1;
    } else {
        // Books matching the names exactly. setPaths() sets the path.
        m_rules = QJsonArray{rule(field, "includesAny", QJsonArray::fromStringList(values))};
    }

    setSortAndFilter(sortField, descending, formats, localOnly);
    refresh();
}

void BooksOf::showEditions()
{
    const int bookId = m_values.value(0).toInt();
    const QVariantMap details = m_details->latestBookDetails(bookId);
    // Offline, where no library can be chosen, all of them
    const int libraryId = m_session->online() ? m_libraryId : -1;
    QHash<int, QVariantMap> onDevice;
    for (const QVariant &value : std::as_const(m_localBooks)) {
        const QVariantMap book = value.toMap();
        onDevice.insert(book.value("id").toInt(), book);
    }

    QVariantList rows;
    for (const QVariant &value : editions(details)) {
        const QVariantMap edition = value.toMap();
        const int id = edition.value("bookId").toInt();
        if (libraryId >= 0 && edition.value("libraryId").toInt() != libraryId)
            continue;
        if (m_onlyListed && !onDevice.contains(id))
            continue;
        const QStringList formats = edition.value("formats").toStringList();
        if (!m_formats.isEmpty() && std::none_of(formats.cbegin(), formats.cend(), [this](const QString &format) {
                return m_formats.contains(format);
            }))
            continue;

        // The edition alone, so without its links
        QVariantMap shown;
        if (onDevice.contains(id) || id == bookId) {
            QVariantMap record = onDevice.contains(id) ? onDevice.value(id) : entryFromDetails(details);
            record.remove("linked");
            // Details have no progress, but its summary does
            const QVariantMap progress = edition.value("progress").toMap();
            if (!onDevice.contains(id) && !progress.isEmpty())
                record.insert("readingProgress", progress.value("percentage"));
            shown = row(record, QString(), m_libraryId);
        } else {
            shown = editionRow(edition, details, m_libraryId);
        }
        shown.insert("seriesText", edition.value("label"));
        rows.append(shown);
    }

    showRows(rows);
}

void BooksOf::setLocalBooks(const QVariantList &books)
{
    if (m_field != "editions") {
        PagedBookList::setLocalBooks(books);
        return;
    }
    m_localBooks = books;
    restartPages();
    showEditions();
}

void BooksOf::setPaths()
{
    // A collection's own are set by show()
    if (m_field != "collection")
        setLibraryPaths(m_session->libraryToQuery(m_libraryId));
}

QVariantList BooksOf::localBooks() const
{
    QVariantList books;
    for (const QVariant &value : localBooksIn(m_libraryId)) {
        const QVariantMap book = value.toMap();
        bool wanted = false;
        if (m_field == "collection") {
            wanted = m_collectionIds.contains(book.value("id"));
        } else if (m_field == "series") {
            wanted = m_values.contains(book.value("seriesName").toString());
        } else {
            for (const QString &author : book.value("authors").toStringList())
                wanted = wanted || m_values.contains(author);
        }
        if (wanted)
            books.append(book);
    }
    return books;
}

QString BooksOf::sortKey(const QVariantMap &book, const QString &field) const
{
    // Position in the collection, oldest first
    if (field == "collectionOrder") {
        const int latest = int(m_collectionIds.indexOf(book.value("id")));
        return QString("%1").arg(m_collectionIds.size() - latest, 8, 10, QChar('0'));
    }
    return PagedBookList::sortKey(book, field);
}

void BooksOf::cacheSaved()
{
    m_database->keepListCaches("booksOf:", CACHED_BOOKS_OF);
}
