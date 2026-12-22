#include "core/bookrecords.h"
#include "core/formats.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QHash>
#include <QLocale>
#include <QRegularExpression>
#include <algorithm>
#include <limits>

namespace bookrecords {

void addNew(QStringList &list, const QStringList &values)
{
    for (const QString &value : values) {
        if (!list.contains(value))
            list.append(value);
    }
}

bool morePages(int page, int pageSize, const QJsonObject &result)
{
    return (page + 1) * pageSize < result.value("total").toInt() && !result.value("items").toArray().isEmpty();
}

QJsonObject rule(const QString &field, const QString &op, const QJsonValue &value)
{
    return QJsonObject{{"type", "rule"}, {"field", field}, {"operator", op}, {"value", value}};
}

QJsonObject group(const QString &join, const QJsonArray &rules)
{
    return QJsonObject{{"type", "group"}, {"join", join}, {"rules", rules}};
}

QString looseText(const QString &text)
{
    QString loose;
    for (const QChar c : text) {
        if (c.isLetterOrNumber())
            loose.append(c.toLower());
    }
    return loose;
}

QStringList words(const QString &text)
{
    static const QRegularExpression notWord(R"([^\p{L}\p{N}]+)");
    return text.split(notWord, Qt::SkipEmptyParts);
}

QString workKey(const QVariantMap &book)
{
    const QVariant group = book.value("linked").toMap().value("groupId");
    return group.isNull() ? "book:" + book.value("id").toString() : "link:" + group.toString();
}

int workCount(const QVariantMap &group)
{
    return group.value(group.contains("workCount") ? "workCount" : "bookCount").toInt();
}

QList<QVariantMap> bookFiles(const QVariantMap &book)
{
    QList<QVariantMap> files;
    for (const QVariant &value : book.value("files").toList()) {
        const QVariantMap file = value.toMap();
        const QString role = file.value("role").toString();
        if (!file.value("format").toString().isEmpty() && (role == "primary" || role == "content"))
            files.append(file);
    }
    std::stable_sort(files.begin(), files.end(), [](const QVariantMap &a, const QVariantMap &b) {
        return a.value("role") == "primary" && b.value("role") != "primary";
    });
    return files;
}

QList<QVariantMap> audioTracks(const QVariantMap &book, const QString &format)
{
    QList<QVariantMap> tracks;
    if (!isAudioFormat(format))
        return tracks;
    // Not bookFiles(), which puts the primary file first, out of track order
    for (const QVariant &value : book.value("files").toList()) {
        const QVariantMap file = value.toMap();
        const QString role = file.value("role").toString();
        if ((role == "primary" || role == "content")
                && file.value("format").toString().compare(format, Qt::CaseInsensitive) == 0)
            tracks.append(file);
    }
    return tracks;
}

qint64 downloadSize(const QVariantMap &book, const QVariantMap &file)
{
    const QString format = file.value("format").toString();
    if (!isAudioFormat(format))
        return file.value("sizeBytes").toLongLong();
    qint64 size = 0;
    for (const QVariantMap &track : audioTracks(book, format))
        size += track.value("sizeBytes").toLongLong();
    return size;
}

// From the record's first file of each kind
QVariantList ownVariants(const QVariantMap &book)
{
    QVariantList variants;
    QStringList kinds;
    for (const QVariantMap &file : bookFiles(book)) {
        const QString format = file.value("format").toString();
        const QString kind = mediaKind(format);
        if (kinds.contains(kind))
            continue;
        kinds.append(kind);
        variants.append(QVariantMap{
            {"bookId", book.value("id")},
            {"fileId", file.value("id")},
            {"format", format.toLower()},
            {"sizeBytes", isAudioFormat(format) ? QVariant(downloadSize(book, file)) : file.value("sizeBytes")},
            {"kind", kind},
            {"book", book},
        });
    }
    return variants;
}

QStringList ownFormats(const QVariantMap &book)
{
    QStringList formats;
    for (const QVariantMap &file : bookFiles(book))
        addNew(formats, {file.value("format").toString().toLower()});
    return formats;
}

QVariantList formatFiles(const QVariantMap &book)
{
    QVariantList files;
    QStringList formats;
    for (const QVariantMap &file : bookFiles(book)) {
        const QString format = file.value("format").toString().toLower();
        if (formats.contains(format))
            continue;
        formats.append(format);
        files.append(QVariantMap{
            {"format", format},
            {"sizeBytes", isAudioFormat(format) ? QVariant(downloadSize(book, file)) : file.value("sizeBytes", 0)},
            {"kind", mediaKind(format)},
        });
    }
    return files;
}

// Ebook versions first: a downloaded ebook opens before its audiobook. The formats follow,
// so an audiobook's row reads like its ebook's.
static void ebooksFirst(QVariantList &variants, QStringList &formats)
{
    std::stable_sort(variants.begin(), variants.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("kind") == "ebook" && b.toMap().value("kind") != "ebook";
    });
    std::stable_sort(formats.begin(), formats.end(), [](const QString &a, const QString &b) {
        return !isAudioFormat(a) && isAudioFormat(b);
    });
}

void mergeRecords(QVariantMap &row, const QList<QVariantMap> &records)
{
    QVariantList variants = row.value("variants").toList();
    QStringList formats = row.value("formats").toStringList();
    QVariantList editionIds = row.value("editionIds").toList();
    for (const QVariantMap &record : records) {
        if (!editionIds.contains(record.value("id")))
            editionIds.append(record.value("id"));
        for (const QVariant &value : ownVariants(record)) {
            const QString kind = value.toMap().value("kind").toString();
            const auto same = std::find_if(variants.begin(), variants.end(), [&kind](const QVariant &v) {
                return v.toMap().value("kind") == kind;
            });
            if (same == variants.end())
                variants.append(value);
            else if (!same->toMap().contains("fileId"))
                *same = value;
        }
        addNew(formats, ownFormats(record));
    }
    ebooksFirst(variants, formats);
    row.insert("variants", variants);
    row.insert("formats", formats);
    row.insert("editionIds", editionIds);
}

// An edition summary's formats, lower-case
static QStringList summaryFormats(const QVariantMap &edition)
{
    QStringList formats;
    for (const QString &format : edition.value("formats").toStringList())
        addNew(formats, {format.toLower()});
    return formats;
}

// A version still to be looked up for each kind of the editions that isn't in kinds:
// {kind, format, bookId, editionIds}, where editionIds are the editions of that kind and
// bookId and format are the first one's
static QVariantList versionsToLookUp(const QList<QVariantMap> &editions, const QStringList &kinds)
{
    QList<QVariantMap> versions;
    for (const QVariantMap &edition : editions) {
        QStringList editionKinds;
        for (const QString &format : summaryFormats(edition)) {
            const QString kind = mediaKind(format);
            if (kinds.contains(kind) || editionKinds.contains(kind))
                continue;
            editionKinds.append(kind);

            const auto pending = std::find_if(versions.begin(), versions.end(), [&kind](const QVariantMap &v) {
                return v.value("kind") == kind;
            });
            if (pending == versions.end()) {
                versions.append(QVariantMap{{"kind", kind}, {"format", format}, {"bookId", edition.value("bookId")},
                                            {"editionIds", QVariantList{edition.value("bookId")}}});
            } else {
                QVariantList ids = pending->value("editionIds").toList();
                ids.append(edition.value("bookId"));
                pending->insert("editionIds", ids);
            }
        }
    }
    return QVariantList(versions.cbegin(), versions.cend());
}

// The linked editions' ids and formats, and a version to look up for each kind the record
// lacks
static void addLinkedEditions(QVariantList &variants, QStringList &formats, QVariantList &editionIds,
                              const QVariantMap &book, int libraryId)
{
    QStringList kinds;
    for (const QVariant &variant : std::as_const(variants))
        kinds.append(variant.toMap().value("kind").toString());

    QList<QVariantMap> inLibrary;
    for (const QVariant &value : book.value("linked").toMap().value("books").toList()) {
        const QVariantMap edition = value.toMap();
        if (libraryId >= 0 && edition.value("libraryId").toInt() != libraryId)
            continue;
        editionIds.append(edition.value("bookId"));
        addNew(formats, summaryFormats(edition));
        inLibrary.append(edition);
    }
    variants += versionsToLookUp(inLibrary, kinds);
}

// Third line, as in the system library: reading status and series, either optional, e.g.
// "19% read | The Rising World - 2", "Completed", "Discworld - 13". Progress (0-100) shows
// whatever the status, as in BookOrbit, since reading doesn't always set one.
static QString statusText(const QVariantMap &book)
{
    const QString status = book.value("readStatus").toMap().value("status").toString();
    const double progress = book.value("readingProgress").toDouble();
    if (isFinished(book))
        return QCoreApplication::translate("BookRecords", "Completed", "@Completed");
    if (status == "on_hold")
        return QCoreApplication::translate("BookRecords", "On hold");
    if (status == "abandoned")
        return QCoreApplication::translate("BookRecords", "Abandoned");
    // Never "0%" or "100%" for a book that is part read
    if (progress > 0)
        return QCoreApplication::translate("BookRecords", "%1 read", "@PercentageRead")
            .arg(QCoreApplication::translate("format", "%1%").arg(QLocale().toString(qBound(1, qRound(progress), 99))));
    if (status == "reading" || status == "rereading")
        return QCoreApplication::translate("BookRecords", "Reading");
    return {};
}

static QString seriesText(const QVariantMap &book)
{
    QString text = book.value("seriesName").toString();
    if (!text.isEmpty() && !book.value("seriesIndex").isNull())
        text += " - " + book.value("seriesIndex").toString();
    return text;
}

QVariantMap entryFromDetails(const QVariantMap &details)
{
    QStringList authors;
    for (const QVariant &author : details.value("authors").toList())   // {id, name, sortName}
        authors.append(author.typeId() == QMetaType::QVariantMap ? author.toMap().value("name").toString()
                                                                 : author.toString());
    QVariantList files;
    for (const QVariant &value : details.value("files").toList()) {
        const QVariantMap file = value.toMap();
        files.append(QVariantMap{{"id", file.value("id")}, {"format", file.value("format")},
                                 {"role", file.value("role")}, {"sizeBytes", file.value("sizeBytes")}});
    }
    QVariantMap entry;
    for (const char *field : {"id", "libraryId", "title", "seriesName", "seriesIndex", "seriesMemberships",
                              "coverVersion", "readStatus", "addedAt"})
        entry.insert(field, details.value(field));
    entry.insert("authors", authors);
    entry.insert("files", files);
    // Details say where its cover came from, not whether it has one
    entry.insert("hasCover", !details.value("coverSource").isNull()
                                 || !details.value("coverMedia").toList().isEmpty());
    entry.insert("readingProgress", QVariant());

    // Its link, as lists give it, so a download of it saves its work
    const QVariantList linkedBooks = details.value("linkedBooks").toList();
    if (!details.value("linkGroupId").isNull() && !linkedBooks.isEmpty()) {
        QVariantList books;
        for (const QVariant &value : linkedBooks) {
            const QVariantMap edition = value.toMap();
            books.append(QVariantMap{{"bookId", edition.value("bookId")}, {"libraryId", edition.value("libraryId")},
                                     {"formats", edition.value("formats")}, {"mediaKind", edition.value("mediaKind")}});
        }
        entry.insert("linked", QVariantMap{{"groupId", details.value("linkGroupId")}, {"books", books},
                                           {"memberCount", books.size() + 1}});
    }
    return entry;
}

// The book itself as one of its editions, made from its details
static QVariantMap selfEdition(const QVariantMap &details)
{
    const QStringList formats = ownFormats(details);
    bool yearOk = false;
    const int year = details.value("publishedDate").toString().left(4).toInt(&yearOk);
    return {
        {"bookId", details.value("id")},
        {"libraryId", details.value("libraryId")},
        {"libraryName", details.value("libraryName").toString()},
        {"title", details.value("title")},
        {"formats", formats},
        {"mediaKind", formats.isEmpty() ? QStringLiteral("ebook") : mediaKind(formats.first())},
        {"isLead", details.value("linkIsLead").toBool()},
        {"editionName", details.value("editionName")},
        {"publisher", details.value("publisher").toString()},
        {"publishedYear", yearOk ? QVariant(year) : QVariant()},
        {"narrators", details.value("narrators")},
    };
}

static bool audioOnly(const QVariantMap &edition)
{
    const QStringList formats = edition.value("formats").toStringList();
    return !formats.isEmpty() && std::all_of(formats.cbegin(), formats.cend(), isAudioFormat);
}

// An edition's label before any library is added to tell it from another
static QString editionLabel(const QVariantMap &edition)
{
    const QString name = edition.value("editionName").toString().trimmed();
    if (!name.isEmpty())
        return name;
    for (const QString &narrator : edition.value("narrators").toStringList()) {
        if (!narrator.trimmed().isEmpty() && audioOnly(edition))
            return narrator.trimmed();
    }
    const QString publisher = edition.value("publisher").toString().trimmed();
    const QVariant year = edition.value("publishedYear");
    const bool hasYear = !year.isNull();
    if (!publisher.isEmpty() && hasYear)
        return publisher + " · " + QString::number(year.toInt());
    if (!publisher.isEmpty())
        return publisher;
    if (hasYear)
        return QString::number(year.toInt());
    return edition.value("libraryName").toString();
}

QVariantList editions(const QVariantMap &details)
{
    const QVariantList linked = details.value("linkedBooks").toList();
    if (linked.isEmpty())
        return {};
    QList<QVariantMap> all{!details.value("linkSelf").isNull() ? details.value("linkSelf").toMap()
                                                               : selfEdition(details)};
    for (const QVariant &value : linked)
        all.append(value.toMap());

    QHash<QString, int> counts;
    for (const QVariantMap &edition : std::as_const(all))
        counts[editionLabel(edition).toLower()]++;

    // Read last, then finished, then never read
    const auto readRank = [](const QVariantMap &e) {
        if (!e.value("lastReadAt").toString().isEmpty())
            return 0;
        return e.value("progress").toMap().value("finished").toBool() ? 1 : 2;
    };
    // Those without a year last
    const auto year = [](const QVariantMap &e) {
        const QVariant value = e.value("publishedYear");
        return value.isNull() ? std::numeric_limits<int>::min() : value.toInt();
    };
    std::stable_sort(all.begin(), all.end(), [&](const QVariantMap &a, const QVariantMap &b) {
        if (a.value("isLead").toBool() != b.value("isLead").toBool())
            return a.value("isLead").toBool();
        if (readRank(a) != readRank(b))
            return readRank(a) < readRank(b);
        const QString aRead = a.value("lastReadAt").toString(), bRead = b.value("lastReadAt").toString();
        if (!aRead.isEmpty() && !bRead.isEmpty() && aRead != bRead)
            return QDateTime::fromString(aRead, Qt::ISODateWithMs) > QDateTime::fromString(bRead, Qt::ISODateWithMs);
        if (audioOnly(a) != audioOnly(b))
            return !audioOnly(a);
        if (year(a) != year(b))
            return year(a) > year(b);
        return a.value("bookId").toInt() < b.value("bookId").toInt();
    });

    QVariantList result;
    for (QVariantMap edition : std::as_const(all)) {
        const QString label = editionLabel(edition);
        const QString library = edition.value("libraryName").toString();
        const bool collides = counts.value(label.toLower()) > 1 && label != library;
        const QStringList formats = summaryFormats(edition);
        QStringList kinds;
        for (const QString &format : formats)
            addNew(kinds, {mediaKind(format)});
        edition.insert("formats", formats);
        edition.insert("label", collides ? label + " · " + library : label);
        edition.insert("kinds", kinds);
        result.append(edition);
    }
    return result;
}

DateUnit dateUnit(const QList<QDate> &dates, bool undated, int sections)
{
    if (dates.isEmpty())
        return DateUnit::Day;

    const auto [first, last] = std::minmax_element(dates.cbegin(), dates.cend());
    const int capacity = std::max(sections - (undated ? 1 : 0), 2);
    const qint64 days = first->daysTo(*last) + 1;
    const int months = (last->year() - first->year()) * 12 + last->month() - first->month() + 1;

    // BookOrbit also groups years in steps, but only past a span no read dates reach
    return days <= capacity ? DateUnit::Day : months <= capacity ? DateUnit::Month : DateUnit::Year;
}

QVariantMap row(const QVariantMap &book, const QString &dateField, int libraryId, DateUnit unit)
{
    QVariantMap row = book;

    // Labelled like the system library: "2026/10/23", "2026/10", "2026" or "Never"
    QString section;
    row.insert("sectionLabel", QString());
    if (!dateField.isEmpty()) {
        const QDateTime when = QDateTime::fromString(book.value(dateField).toString(), Qt::ISODateWithMs);
        if (when.isValid()) {
            const QString format = unit == DateUnit::Day ? "yyyy-MM-dd" : unit == DateUnit::Month ? "yyyy-MM" : "yyyy";
            section = when.toLocalTime().date().toString(format);
            row.insert("sectionLabel", QString(section).replace('-', '/'));
        } else {
            section = "never";
            row.insert("sectionLabel", neverLabel());
        }
    }
    row.insert("section", section);
    row.insert("sectionStart", false);

    row.insert("statusText", statusText(book));
    row.insert("seriesText", seriesText(book));

    QVariantList variants = ownVariants(book);
    QStringList formats = ownFormats(book);
    QVariantList editionIds{book.value("id")};
    addLinkedEditions(variants, formats, editionIds, book, libraryId);
    ebooksFirst(variants, formats);
    row.insert("variants", variants);
    row.insert("formats", formats);
    row.insert("editionIds", editionIds);
    row.insert("editionsLibraryId", libraryId);
    return row;
}

// An edition the device has no record of, from its summary
static QVariantMap summaryRow(const QVariantMap &edition, const QVariantMap &details, int libraryId)
{
    const QVariantMap work = entryFromDetails(details);
    const QVariantMap progress = edition.value("progress").toMap();
    const QVariant title = edition.value("title");
    const QVariantMap entry{
        {"id", edition.value("bookId")},
        {"libraryId", edition.value("libraryId")},
        {"title", title.isNull() ? work.value("title") : title},
        {"authors", work.value("authors")},
        {"coverVersion", edition.value("coverUpdatedAt").toString()},
        {"readingProgress", progress.isEmpty() ? QVariant() : progress.value("percentage")},
        {"readStatus", progress.value("finished").toBool() ? QVariant(QVariantMap{{"status", "read"}}) : QVariant()},
    };
    QVariantMap shown = row(entry, QString(), libraryId);

    // Its files come with its details, when it's downloaded
    QVariantList variants = versionsToLookUp({edition}, {});
    QStringList formats = summaryFormats(edition);
    ebooksFirst(variants, formats);
    shown.insert("variants", variants);
    shown.insert("formats", formats);
    return shown;
}

QVariantMap editionRow(const QVariantMap &edition, const QVariantMap &details, const QVariantMap &record,
                       int libraryId)
{
    QVariantMap shown;
    if (!record.isEmpty() || edition.value("bookId").toInt() == details.value("id").toInt()) {
        QVariantMap entry = record;
        if (entry.isEmpty()) {
            entry = entryFromDetails(details);

            // Details have no progress, but its summary does
            const QVariantMap progress = edition.value("progress").toMap();
            if (!progress.isEmpty())
                entry.insert("readingProgress", progress.value("percentage"));
        }
        // The edition alone
        entry.remove("linked");
        shown = row(entry, QString(), libraryId);
    } else {
        shown = summaryRow(edition, details, libraryId);
    }

    shown.insert("seriesText", edition.value("label"));
    return shown;
}

bool isFinished(const QVariantMap &book)
{
    const QString status = book.value("readStatus").toMap().value("status").toString();
    return status == "read" || status == "skimmed" || book.value("readingProgress").toDouble() >= 100;
}

QStringList seriesNames(const QVariantMap &book)
{
    QStringList names;
    for (const QVariant &membership : book.value("seriesMemberships").toList())
        names.append(membership.toMap().value("seriesName").toString());
    if (names.isEmpty() && !book.value("seriesName").toString().isEmpty())
        names.append(book.value("seriesName").toString());
    return names;
}

QVariantList booksIn(const QVariantList &books, int libraryId)
{
    if (libraryId < 0)
        return books;
    QVariantList inLibrary;
    for (const QVariant &book : books) {
        const QVariant id = book.toMap().value("libraryId");
        if (!id.isValid() || id.toInt() == libraryId)
            inLibrary.append(book);
    }
    return inLibrary;
}

bool inChosenFormats(const QStringList &formats, const QStringList &chosen)
{
    return chosen.isEmpty() || std::any_of(formats.cbegin(), formats.cend(), [&chosen](const QString &format) {
        return chosen.contains(format);
    });
}

QString authorSortKey(const QString &name)
{
    const int space = name.trimmed().lastIndexOf(' ');
    return space < 0 ? name.trimmed() : name.mid(space + 1) + ", " + name.left(space);
}

void sortAuthors(QStringList &authors)
{
    std::sort(authors.begin(), authors.end(), [](const QString &a, const QString &b) {
        return QString::localeAwareCompare(authorSortKey(a).toLower(), authorSortKey(b).toLower()) < 0;
    });
}

void sortFormats(QStringList &formats)
{
    static const QStringList order = ebookFormats() + audioFormats();
    std::stable_sort(formats.begin(), formats.end(), [](const QString &a, const QString &b) {
        return uint(order.indexOf(a)) < uint(order.indexOf(b));   // unknown ones last
    });
}

QString letterSection(const QString &key)
{
    const QChar first = key.isEmpty() ? QChar() : key.at(0).toUpper();
    return first >= 'A' && first <= 'Z' ? QString(first) : QString("#");
}

QString neverLabel()
{
    return QCoreApplication::translate("BookRecords", "Never", "@Never");
}

}
