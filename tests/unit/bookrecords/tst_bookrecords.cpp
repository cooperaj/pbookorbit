#include <QTest>

#include "core/bookrecords.h"

using namespace bookrecords;

// Book records as the server lists them, with only the fields under test
class TestBookRecords : public QObject
{
    Q_OBJECT

    static QVariantMap file(int id, const QString &format, const QString &role)
    {
        return {{"id", id}, {"format", format}, {"role", role}, {"sizeBytes", id * 1000}};
    }

    static QVariantMap record(int id, const QString &title, const QString &author, const QVariantList &files)
    {
        return {{"id", id}, {"title", title}, {"authors", QStringList{author}}, {"files", files}};
    }

    static QStringList kinds(const QVariantList &variants)
    {
        QStringList kinds;
        for (const QVariant &variant : variants)
            kinds.append(variant.toMap().value("kind").toString());
        return kinds;
    }

    // A linked book's own summary, with another edition so it has editions at all
    static QVariantMap withOther(const QVariantMap &self)
    {
        QVariantMap edition{{"bookId", 1}, {"libraryName", "Books"}, {"formats", QStringList{"epub"}}};
        edition.insert(self);
        return {{"id", 1}, {"linkSelf", edition},
                {"linkedBooks", QVariantList{QVariantMap{{"bookId", 2}, {"libraryName", "Books"},
                                                         {"formats", QStringList{"epub"}}, {"editionName", "Other"}}}}};
    }

    static QStringList labels(const QVariantList &editions)
    {
        QStringList labels;
        for (const QVariant &edition : editions)
            labels.append(edition.toMap().value("label").toString());
        return labels;
    }

private slots:
    // Only the book's own files count, the main format first
    void bookFilesSkipCoversAndPutThePrimaryFirst()
    {
        const QVariantMap book = record(1, "T", "A", {
            file(1, "jpg", "cover"),
            file(2, "azw3", "content"),
            file(3, "", "content"),
            file(4, "epub", "primary"),
        });

        QCOMPARE(formatFiles(book), (QVariantList{
            QVariantMap{{"format", "epub"}, {"sizeBytes", 4000}, {"kind", "ebook"}},
            QVariantMap{{"format", "azw3"}, {"sizeBytes", 2000}, {"kind", "ebook"}},
        }));
        QCOMPARE(ownFormats(book), (QStringList{"epub", "azw3"}));
    }

    // A record offers at most one ebook and one audiobook to download
    void oneVersionOfEachKind()
    {
        const QVariantMap book = record(7, "T", "A", {
            file(1, "EPUB", "primary"), file(2, "mobi", "content"), file(3, "m4b", "content"),
        });

        const QVariantList variants = ownVariants(book);

        QCOMPARE(kinds(variants), (QStringList{"ebook", "audiobook"}));
        QCOMPARE(variants.first().toMap().value("format").toString(), QString("epub"));
        QCOMPARE(variants.first().toMap().value("bookId").toInt(), 7);
        QCOMPARE(variants.last().toMap().value("fileId").toInt(), 3);
    }

    // An audiobook in several files is all its tracks in the server's order, its size theirs
    void anAudiobooksTracksAreAllItsFiles()
    {
        const QVariantMap book = record(8, "T", "A", {
            file(3, "mp3", "content"), file(1, "mp3", "primary"), file(2, "mp3", "content"),
            file(4, "jpg", "cover"), file(5, "epub", "content"),
        });

        QList<int> ids;
        for (const QVariantMap &track : audioTracks(book, "MP3"))
            ids.append(track.value("id").toInt());
        QCOMPARE(ids, (QList<int>{3, 1, 2}));
        QVERIFY(audioTracks(book, "epub").isEmpty());

        // The primary file is a track, so the audiobook comes first
        const QVariantList variants = ownVariants(book);
        QCOMPARE(kinds(variants), (QStringList{"audiobook", "ebook"}));
        QCOMPARE(variants.first().toMap().value("sizeBytes").toLongLong(), qint64(6000));
        QCOMPARE(variants.last().toMap().value("sizeBytes").toLongLong(), qint64(5000));
        QCOMPARE(formatFiles(book).first().toMap().value("sizeBytes").toLongLong(), qint64(6000));
    }

    // Linked editions are one work, whatever their titles; other books are their own
    void workIsTheLinkGroupElseTheBook()
    {
        QVariantMap linked = record(1, "Dune", "Frank Herbert", {});
        linked.insert("linked", QVariantMap{{"groupId", 7}});

        QCOMPARE(workKey(linked), QString("link:7"));
        QCOMPARE(workKey(record(2, "Dune", "Frank Herbert", {})), QString("book:2"));
    }

    // Linked editions count once where the server says how many works there are
    void groupsCountWorks()
    {
        QCOMPARE(workCount({{"bookCount", 6}, {"workCount", 1}}), 1);
        QCOMPARE(workCount({{"bookCount", 6}}), 6);
    }

    // A row shows its linked editions' formats, and the kinds only they have as versions to
    // look up, from the list's library only unless it lists every library
    void rowHasLinkedEditions_data()
    {
        QTest::addColumn<int>("libraryId");
        QTest::addColumn<QStringList>("formats");
        QTest::addColumn<QVariantList>("audiobookIds");
        QTest::addColumn<QVariantList>("editionIds");
        QTest::newRow("its library") << 1 << QStringList{"epub", "pdf", "m4b"} << QVariantList{21}
                                     << QVariantList{1, 21, 42};
        QTest::newRow("every library") << -1 << QStringList{"epub", "pdf", "m4b", "mp3"} << QVariantList{21, 40}
                                       << QVariantList{1, 21, 40, 42};
    }
    void rowHasLinkedEditions()
    {
        QFETCH(int, libraryId);
        QFETCH(QStringList, formats);
        QFETCH(QVariantList, audiobookIds);
        QFETCH(QVariantList, editionIds);
        QVariantMap book = record(1, "T", "A", {file(11, "epub", "primary")});
        const auto edition = [](int id, int library, const QStringList &formats) {
            return QVariantMap{{"bookId", id}, {"libraryId", library}, {"formats", formats}};
        };
        book.insert("linked", QVariantMap{{"groupId", 7}, {"books", QVariantList{
            edition(21, 1, {"m4b"}), edition(40, 2, {"mp3"}), edition(42, 1, {"pdf"}),
        }}});

        const QVariantMap shown = row(book, {}, libraryId);

        QCOMPARE(shown.value("formats").toStringList(), formats);
        QCOMPARE(shown.value("editionIds").toList(), editionIds);
        QCOMPARE(shown.value("editionsLibraryId").toInt(), libraryId);
        const QVariantList variants = shown.value("variants").toList();
        QCOMPARE(kinds(variants), (QStringList{"ebook", "audiobook"}));
        QCOMPARE(variants.first().toMap().value("fileId").toInt(), 11);
        const QVariantMap audiobook = variants.last().toMap();
        QCOMPARE(audiobook.value("editionIds").toList(), audiobookIds);
        QCOMPARE(audiobook.value("bookId"), audiobookIds.first());
        QCOMPARE(audiobook.value("format").toString(), QString("m4b"));
        QVERIFY(!audiobook.contains("fileId"));
    }

    // An edition the device has no record of: itself alone, with the work's authors, its
    // files to look up and its label
    void editionRowIsTheEditionAlone()
    {
        const QVariantMap edition{{"bookId", 42}, {"libraryId", 1}, {"title", QVariant()},
                                  {"formats", QStringList{"m4b", "pdf"}}, {"coverUpdatedAt", "2026-01-03T10:00:00.000Z"},
                                  {"progress", QVariantMap{{"percentage", 30}, {"finished", false}}},
                                  {"label", "Macmillan Audio · 2007"}};
        const QVariantMap details{{"id", 1}, {"title", "Dune"},
                                  {"authors", QVariantList{QVariantMap{{"name", "Frank Herbert"}}}}};

        const QVariantMap shown = editionRow(edition, details, {}, 1);

        QCOMPARE(shown.value("id").toInt(), 42);
        QCOMPARE(shown.value("title").toString(), QString("Dune"));
        QCOMPARE(shown.value("authors").toStringList(), QStringList{"Frank Herbert"});
        QCOMPARE(shown.value("coverVersion").toString(), QString("2026-01-03T10:00:00.000Z"));
        QCOMPARE(shown.value("statusText").toString(), QString("30% read"));
        QCOMPARE(shown.value("seriesText").toString(), QString("Macmillan Audio · 2007"));
        QCOMPARE(shown.value("formats").toStringList(), (QStringList{"pdf", "m4b"}));
        QCOMPARE(shown.value("editionIds").toList(), QVariantList{42});
        const QVariantList variants = shown.value("variants").toList();
        QCOMPARE(variants.size(), 2);
        for (const QVariant &variant : variants) {
            QCOMPARE(variant.toMap().value("editionIds").toList(), QVariantList{42});
            QVERIFY(!variant.toMap().contains("fileId"));
        }
    }

    // An edition opened from its details keeps its link, so its download saves its work
    void entryFromDetailsKeepsItsLink()
    {
        const QVariantMap details{{"id", 41}, {"title", "Dune"}, {"linkGroupId", 7}, {"linkedBooks", QVariantList{
            QVariantMap{{"bookId", 1}, {"libraryId", 1}, {"formats", QStringList{"epub"}}, {"mediaKind", "ebook"},
                        {"editionName", QVariant()}},
        }}};

        const QVariantMap linked = entryFromDetails(details).value("linked").toMap();

        QCOMPARE(linked.value("groupId").toInt(), 7);
        QCOMPARE(linked.value("memberCount").toInt(), 2);
        QCOMPARE(linked.value("books").toList().first().toMap().keys(),
                 (QStringList{"bookId", "formats", "libraryId", "mediaKind"}));
        QVERIFY(!entryFromDetails({{"id", 2}, {"title", "Hyperion"}}).contains("linked"));
    }

    // A downloaded edition's version replaces the one still to be looked up
    void editionOnTheDeviceFillsInItsVersion()
    {
        QVariantMap book = record(1, "T", "A", {file(11, "epub", "primary")});
        book.insert("linked", QVariantMap{{"groupId", 7}, {"books", QVariantList{
            QVariantMap{{"bookId", 21}, {"libraryId", 1}, {"formats", QStringList{"m4b"}}},
        }}});
        QVariantMap shown = row(book);

        mergeRecords(shown, {record(21, "T", "A", {file(211, "m4b", "primary")})});

        const QVariantList variants = shown.value("variants").toList();
        QCOMPARE(kinds(variants), (QStringList{"ebook", "audiobook"}));
        QCOMPARE(variants.last().toMap().value("fileId").toInt(), 211);
        QCOMPARE(shown.value("formats").toStringList(), (QStringList{"epub", "m4b"}));
    }

    void editionLabels_data()
    {
        QTest::addColumn<QVariantMap>("edition");
        QTest::addColumn<QString>("label");
        QTest::newRow("its edition name") << QVariantMap{{"editionName", " 50th Anniversary "}, {"publisher", "Ace"},
                                                         {"publishedYear", 2015}} << "50th Anniversary";
        QTest::newRow("an audiobook's narrator") << QVariantMap{{"formats", QStringList{"m4b"}},
                                                                {"narrators", QStringList{" ", "Scott Brick"}}}
                                                 << "Scott Brick";
        QTest::newRow("not an ebook's narrator") << QVariantMap{{"narrators", QStringList{"Scott Brick"}},
                                                                {"publisher", "Ace"}, {"publishedYear", 1990}}
                                                 << "Ace · 1990";
        QTest::newRow("its publisher") << QVariantMap{{"publisher", "Ace"}, {"publishedYear", QVariant()}} << "Ace";
        QTest::newRow("its year") << QVariantMap{{"publishedYear", 1990}} << "1990";
        QTest::newRow("its library") << QVariantMap{} << "Books";
    }

    void editionLabels()
    {
        QFETCH(QVariantMap, edition);
        QFETCH(QString, label);

        const QVariantList all = bookrecords::editions(withOther(edition));

        const auto own = std::find_if(all.cbegin(), all.cend(), [](const QVariant &e) {
            return e.toMap().value("bookId").toInt() == 1;
        });
        QCOMPARE(own->toMap().value("label").toString(), label);
    }

    // Two that would read the same get their library
    void sameLabelsGetTheirLibrary()
    {
        const QVariantMap details{
            {"linkSelf", QVariantMap{{"bookId", 1}, {"libraryName", "Books"}, {"formats", QStringList{"epub"}},
                                     {"publisher", "Ace"}, {"publishedYear", 1990}}},
            {"linkedBooks", QVariantList{QVariantMap{{"bookId", 2}, {"libraryName", "Imports"}, {"formats", QStringList{"pdf"}},
                                                     {"publisher", "ace"}, {"publishedYear", 1990}}}},
        };

        QCOMPARE(labels(bookrecords::editions(details)), (QStringList{"Ace · 1990 · Books", "ace · 1990 · Imports"}));
    }

    // The lead, then those read (the latest first), then finished, then ebooks before
    // audiobooks, newest first, those without a year last, then by id
    void editionsInBookOrbitsOrder()
    {
        const auto edition = [](int id, const QVariantMap &fields) {
            QVariantMap e{{"bookId", id}, {"libraryName", "Books"}, {"formats", QStringList{"epub"}},
                          {"editionName", QString::number(id)}};
            e.insert(fields);
            return QVariant(e);
        };
        const QVariantMap details{
            {"linkSelf", edition(1, {{"publishedYear", 2000}})},
            {"linkedBooks", QVariantList{
                edition(2, {{"formats", QStringList{"m4b"}}, {"publishedYear", 2010}}),
                edition(3, {{"isLead", true}}),
                edition(4, {{"lastReadAt", "2026-01-01T10:00:00.000Z"}}),
                edition(5, {{"lastReadAt", "2026-06-01T10:00:00.000Z"}}),
                edition(6, {{"progress", QVariantMap{{"percentage", 100}, {"finished", true}}}}),
                edition(7, {{"publishedYear", QVariant()}}),
                edition(8, {{"publishedYear", 2020}}),
                edition(9, {{"publishedYear", 2020}}),
            }},
        };

        QCOMPARE(labels(bookrecords::editions(details)), (QStringList{"3", "5", "4", "6", "8", "9", "1", "7", "2"}));
    }

    // Without linkSelf, the book's own edition comes from its details
    void editionsWithoutLinkSelf()
    {
        const QVariantMap details{
            {"id", 1}, {"title", "Dune"}, {"publisher", "Chilton Books"}, {"publishedDate", "1965-08-01"},
            {"files", QVariantList{QVariantMap{{"id", 11}, {"format", "EPUB"}, {"role", "primary"}}}},
            {"linkedBooks", QVariantList{
                QVariantMap{{"bookId", 41}, {"isLead", true}, {"editionName", "50th Anniversary"}, {"formats", QStringList{"epub"}}},
                QVariantMap{{"bookId", 40}, {"publisher", "Macmillan Audio"}, {"narrators", QStringList{"Scott Brick"}},
                            {"formats", QStringList{"m4b"}}},
            }},
        };

        QStringList shown;
        for (const QVariant &value : bookrecords::editions(details)) {
            const QVariantMap edition = value.toMap();
            shown.append(edition.value("bookId").toString() + " " + edition.value("label").toString() + " "
                         + edition.value("kinds").toStringList().join(","));
        }

        QCOMPARE(shown, (QStringList{"41 50th Anniversary ebook", "1 Chilton Books · 1965 ebook", "40 Scott Brick audiobook"}));
        QVERIFY(bookrecords::editions({{"id", 2}, {"linkedBooks", QVariantList()}}).isEmpty());
    }

    // The third line of a book's row
    void statusAndSeries_data()
    {
        QTest::addColumn<QString>("status");
        QTest::addColumn<double>("progress");
        QTest::addColumn<QString>("statusText");
        QTest::newRow("unread") << "" << 0.0 << "";
        QTest::newRow("reading, no progress") << "reading" << 0.0 << "Reading";
        QTest::newRow("part read") << "" << 19.4 << "19% read";
        QTest::newRow("barely started") << "reading" << 0.2 << "1% read";
        QTest::newRow("nearly done") << "reading" << 99.8 << "99% read";
        QTest::newRow("at the end") << "reading" << 100.0 << "Completed";
        QTest::newRow("skimmed") << "skimmed" << 0.0 << "Completed";
        QTest::newRow("on hold") << "on_hold" << 40.0 << "On hold";
        QTest::newRow("abandoned") << "abandoned" << 0.0 << "Abandoned";
    }

    void statusAndSeries()
    {
        QFETCH(QString, status);
        QFETCH(double, progress);
        QFETCH(QString, statusText);
        QVariantMap book = record(1, "T", "A", {});
        book.insert("readStatus", QVariantMap{{"status", status}});
        book.insert("readingProgress", progress);
        book.insert("seriesName", "Discworld");
        book.insert("seriesIndex", 13);

        const QVariantMap shown = row(book);

        QCOMPARE(shown.value("statusText").toString(), statusText);
        QCOMPARE(shown.value("seriesText").toString(), QString("Discworld - 13"));
        QCOMPARE(isFinished(book), statusText == "Completed");
    }

    // Lists sorted by date start a section each day, with books never opened last
    void sectionedByDay()
    {
        QVariantMap book = record(1, "T", "A", {});
        book.insert("addedAt", "2026-10-23T12:00:00.000Z");

        const QVariantMap added = row(book, "addedAt");
        const QVariantMap opened = row(book, "lastOpenedAt");
        const QVariantMap unsectioned = row(book);

        QCOMPARE(added.value("section").toString(), QString("2026-10-23"));
        QCOMPARE(added.value("sectionLabel").toString(), QString("2026/10/23"));
        QCOMPARE(opened.value("sectionLabel").toString(), QString("Never"));
        QCOMPARE(unsectioned.value("section").toString(), QString());
    }

    // Read dates go by day while their span fits the sections, then by month, then by year,
    // one section kept for books never read, as the server's buckets do
    void sectionedByTheUnitThatFits()
    {
        const QDate first(2026, 10, 1);

        QCOMPARE(dateUnit({first, first.addDays(63)}, false, 64), DateUnit::Day);
        QCOMPARE(dateUnit({first, first.addDays(63)}, true, 64), DateUnit::Month);
        QCOMPARE(dateUnit({first, first.addMonths(63)}, false, 64), DateUnit::Month);
        QCOMPARE(dateUnit({first, first.addMonths(64)}, false, 64), DateUnit::Year);

        QVariantMap book = record(1, "T", "A", {});
        book.insert("lastOpenedAt", "2026-10-23T12:00:00.000Z");
        QCOMPARE(row(book, "lastOpenedAt", -1, DateUnit::Month).value("sectionLabel").toString(), QString("2026/10"));
        QCOMPARE(row(book, "lastOpenedAt", -1, DateUnit::Year).value("section").toString(), QString("2026"));
    }

    // A book in several series lists them all; older records only name one
    void seriesOfABook()
    {
        QVariantMap book{{"seriesName", "Expanse"}};
        QCOMPARE(seriesNames(book), QStringList{"Expanse"});

        book.insert("seriesMemberships", QVariantList{
            QVariantMap{{"seriesName", "Cosmere"}}, QVariantMap{{"seriesName", "Mistborn"}},
        });
        QCOMPARE(seriesNames(book), (QStringList{"Cosmere", "Mistborn"}));
    }

    // Authors sort by surname, under its letter
    void authorsBySurname()
    {
        QStringList authors{"George R.R. Martin", "Adrian Tchaikovsky", "Iain M. Banks", "Plato"};

        sortAuthors(authors);

        QCOMPARE(authors, (QStringList{"Iain M. Banks", "George R.R. Martin", "Plato", "Adrian Tchaikovsky"}));
        QCOMPARE(authorSortKey("George R.R. Martin"), QString("Martin, George R.R."));
        QCOMPARE(letterSection(authorSortKey("Iain M. Banks")), QString("B"));
        QCOMPARE(letterSection("2001"), QString("#"));
    }

    // Ebooks before audiobooks, unknown formats last
    void formatsInBookOrbitsOrder()
    {
        QStringList formats{"txt", "m4b", "pdf", "epub"};

        sortFormats(formats);

        QCOMPARE(formats, (QStringList{"epub", "pdf", "m4b", "txt"}));
    }
};

QTEST_GUILESS_MAIN(TestBookRecords)
#include "tst_bookrecords.moc"
