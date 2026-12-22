#pragma once

#include <QDate>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <utility>

// BookOrbit's book records as the server lists them, and the rows the lists show for them
namespace bookrecords {

// Adds those of values not already in list, in order
void addNew(QStringList &list, const QStringList &values);

// Whether a paged reply ({items, total}) has pages after this one
bool morePages(int page, int pageSize, const QJsonObject &result);

// Filter parts for BookOrbit's book queries
QJsonObject rule(const QString &field, const QString &op, const QJsonValue &value);
QJsonObject group(const QString &join, const QJsonArray &rules);

// Lower-case letters and digits only, so "Carl’s" matches "Carl's" and "S.A." matches "S. A."
QString looseText(const QString &text);
// The words of some text, without the punctuation around and inside them
QStringList words(const QString &text);

// Identifies a work: "link:<groupId>" for a book BookOrbit links to other editions,
// otherwise "book:<id>"
QString workKey(const QVariantMap &book);
// A series', author's or collection's number of works, its linked editions counted once:
// workCount where the server sends it, else bookCount
int workCount(const QVariantMap &group);

// A record's book files, primary first: those with a format and the role "primary" or
// "content" (the same book in another format). Cover, metadata and supplement files are
// skipped.
QList<QVariantMap> bookFiles(const QVariantMap &book);
// An audiobook's tracks: the record's book files in this audio format, in the server's
// order (BookOrbit lists them by track). One file for a single-file audiobook, none for an
// ebook format.
QList<QVariantMap> audioTracks(const QVariantMap &book, const QString &format);
// The bytes of a book file, or of all its tracks for an audiobook
qint64 downloadSize(const QVariantMap &book, const QVariantMap &file);
// A list entry for a book from its details (GET /books/:id), such as another edition the
// lists haven't shown: authors as names, the files the lists give, whether it has a cover,
// and linked as lists give it
QVariantMap entryFromDetails(const QVariantMap &details);
// Every edition of a book's work, the book's own included, from its details (linkSelf and
// linkedBooks), in BookOrbit's order: the lead edition, then those read (the latest first)
// and those finished, then ebooks before audiobooks, newest first, then by id. Each is its
// summary as BookOrbit gives it plus label and kinds ("ebook", "audiobook"). Labelled as
// BookOrbit does: its edition name, else an audio-only edition's narrator, else publisher
// and year, else its library, with the library added where two would read the same.
// Without linkSelf (servers before book-editions) the book's own summary is made from its
// details, as the web client's selfEditionSummary() does. Empty for a book with no other
// editions.
QVariantList editions(const QVariantMap &details);
// A record's versions of the book, at most one ebook and one audiobook: [{bookId, fileId,
// format, sizeBytes, kind: "ebook" | "audiobook", book}], where book is the record to
// download from and an audiobook's sizeBytes counts all its tracks
QVariantList ownVariants(const QVariantMap &book);
// Every book format a record has, primary first: "epub", "azw3", ...
QStringList ownFormats(const QVariantMap &book);
// A record's book files, one per format, primary first: [{format, sizeBytes, kind}], an
// audiobook's sizeBytes counting all its tracks
QVariantList formatFiles(const QVariantMap &book);

// Merges a work's other records on the device (its downloaded editions) into a row's
// variants, formats and editionIds. Their versions replace those still to be looked up.
void mergeRecords(QVariantMap &row, const QList<QVariantMap> &records);

// How a list sorted by date is sectioned
enum class DateUnit { Day, Month, Year };
// The finest unit whose span of dates fits in that many sections, one of them kept for
// books without a date, as BookOrbit's jump buckets choose it
DateUnit dateUnit(const QList<QDate> &dates, bool undated, int sections);

// A list row for a record: statusText, seriesText, variants, formats and editionIds, and no
// section start. Its variants, formats and editionIds are its own and those of the editions
// BookOrbit links it to (linked.books) in libraryId, or in any library for -1, in
// BookOrbit's order. A kind only linked editions have gets a version still to be looked up,
// {kind, format, bookId, editionIds}, without fileId, sizeBytes or book: editionIds are
// those editions, bookId the first. With dateField
// ("addedAt" or "lastOpenedAt") the row's section is the unit of that date it falls in
// ("yyyy-MM-dd", "yyyy-MM" or "yyyy", labelled "yyyy/MM/dd", "yyyy/MM" or "yyyy"), or
// "never". editionsLibraryId is libraryId, where the row's Editions list starts.
QVariantMap row(const QVariantMap &book, const QString &dateField = {}, int libraryId = -1,
                DateUnit unit = DateUnit::Day);
// A row of the Editions list for one of a work's editions (from editions(), details being
// the work's details): the edition alone, without its links, its label as its seriesText.
// From record, its record on the device, if it has one. Else the book the details are of
// comes from them, with its summary's progress. Else it comes from its summary: its own
// title (the work's if it has none), the work's authors, its progress and formats, and a
// version still to be looked up for each of its kinds.
QVariantMap editionRow(const QVariantMap &edition, const QVariantMap &details, const QVariantMap &record,
                       int libraryId);

// Read, skimmed or at 100%, which a row shows as "Completed"
bool isFinished(const QVariantMap &book);
// Every series a book is in
QStringList seriesNames(const QVariantMap &book);
// The books in a library, or all of them for -1. Books saved without a libraryId are in
// every library.
QVariantList booksIn(const QVariantList &books, int libraryId);
// Whether a book in these formats is in a list of the chosen formats: any of them is
// chosen, or none is (every format)
bool inChosenFormats(const QStringList &formats, const QStringList &chosen);

// "George R.R. Martin" -> "Martin, George R.R.". Close enough to BookOrbit's author sort
// names, which list entries don't include.
QString authorSortKey(const QString &name);
// By surname
void sortAuthors(QStringList &authors);
// Ebooks before audiobooks, each in BookOrbit's order of formats
void sortFormats(QStringList &formats);
// "A" to "Z" for keys starting with a letter, otherwise "#", matching BookOrbit
QString letterSection(const QString &key);
// The section label for books never read, in a list by read date
QString neverLabel();

}
