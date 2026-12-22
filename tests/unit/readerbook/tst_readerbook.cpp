#include "core/readerbook.h"

#include <QTemporaryFile>
#include <QTest>

// Numeric text CFIs in a local EPUB.
class TestReaderBook : public QObject
{
    Q_OBJECT
    QString path;

private slots:
    void initTestCase()
    {
        path = QFINDTESTDATA("sample.epub");
        QVERIFY(!path.isEmpty());
    }

    void followsSpineOrderAndNestedText()
    {
        const auto start = readerbook::locate(path, "pbr:/webkit?##epubcfi(/6/2!/4/2/2/1)");
        QCOMPARE(start.cfi, QString("epubcfi(/6/2!/4/2/2/1:0)"));
        QCOMPARE(start.percentage, 0.0);
        QCOMPARE(readerbook::locate(path, "epubcfi(/6/2!/4/2/3:0)").percentage, 20.0);
        QCOMPARE(readerbook::locate(path, "epubcfi(/6/2!/4/2/5:1)").percentage, 40.0);
        QCOMPARE(readerbook::locate(path, "epubcfi(/6/4!/4/2/1:3)").percentage, 80.0);
        QCOMPARE(readerbook::locate(path, "epubcfi(/6/4!/4/2/1:5)").percentage, 100.0);
    }

    void checksNestedElementIds()
    {
        const auto epub = QFINDTESTDATA("assertions.epub");
        const QString plain = "epubcfi(/6/16!/4/2/4/4/2/1:0)";
        const QString withIds = "epubcfi(/6/16!/4/2[section-a]/4/4[part-b]/2/1:0)";
        const auto expected = readerbook::locate(epub, plain);
        QCOMPARE(expected.cfi, plain);
        const auto checked = readerbook::locate(epub, withIds);
        QCOMPARE(checked.cfi, plain);
        QVERIFY(checked.issue.isEmpty());
        QCOMPARE(checked.percentage, expected.percentage);
        const auto wrongId = readerbook::locate(epub, QString(withIds).replace("section-a", "other"));
        QVERIFY(wrongId.cfi.isEmpty());
        QCOMPARE(wrongId.issue, "element-id");

        const auto beyondText = readerbook::locate(epub, QString(withIds).replace(":0", ":3"));
        QVERIFY(beyondText.cfi.isEmpty());
        QCOMPARE(beyondText.issue, "offset");

        for (const auto &bad : {QString(withIds).replace("part-b", "section-a"),
                                QString(withIds).replace("/1:", "/1[part-b]:"),
                                QString(withIds).replace("part-b", "part-b;extra"),
                                QString(withIds).replace("/4/4[", "/2/4[")})
            QVERIFY2(readerbook::locate(epub, bad).cfi.isEmpty(), qPrintable(bad));
    }

    void resumesAtFirstTextInRange()
    {
        const auto epub = QFINDTESTDATA("assertions.epub");
        const QString common = "epubcfi(/6/16!/4/2[section-a]/4";
        const QString range = common + ",/2,/4[part-b]/2/1:2)";
        const QString first = "epubcfi(/6/16!/4/2/4/4/2/1:0)";
        const auto result = readerbook::locate(epub, range);
        QCOMPARE(result.issue, QString{});
        QCOMPARE(result.cfi, first);
        QCOMPARE(result.percentage, readerbook::locate(epub, first).percentage);
        QCOMPARE(result.rangeEnd, QString("epubcfi(/6/16!/4/2/4/4/2/1:2)"));

        const auto nested = readerbook::locate(epub, common + "/4[part-b],/2,/2/1:1)");
        QCOMPARE(nested.cfi, first);
        const auto text = readerbook::locate(path, "epubcfi(/6/2!/4/2,/2/1:1,/5:1)");
        QCOMPARE(text.cfi, QString("epubcfi(/6/2!/4/2/2/1:1)"));
        QCOMPARE(text.percentage, 10.0);

        for (const auto &bad : {QString(range).replace("part-b", "wrong"),
                                QString(range).replace(",/2,", ",/2[wrong],"),
                                QString(range).replace(",/2,", ",/6,"),
                                QString(range).replace(":2)", ":3)"),
                                QString(range).replace(":2)", ":0)")})
            QVERIFY2(readerbook::locate(epub, bad).cfi.isEmpty(), qPrintable(bad));
        QVERIFY(readerbook::locate(path, "epubcfi(/6/2!/4/2,/5:1,/2/1:1)").cfi.isEmpty());
    }

    void rejectsUnsupportedOrMissingLocations()
    {
        for (const auto *cfi : {"epubcfi(/6/3!/4/2/1:0)", "epubcfi(/6/6!/4/2/1:0)",
                                "epubcfi(/6/2!/4/2/1:0)", "epubcfi(/6/2!/4/2/3:2)",
                                "epubcfi(/6/4!/4/2/1:2)", "epubcfi(/6/4!/4/2/1:6)",
                                "epubcfi(/6/4!/4/2/1:0[assertion])", "epubcfi(/6/4!/4/2/1:0) extra"}) {
            const auto result = readerbook::locate(path, cfi);
            QVERIFY2(result.cfi.isEmpty(), cfi);
            QCOMPARE(result.percentage, -1.0);
            QVERIFY(!result.issue.isEmpty());
        }
    }

    void rejectsDamagedAndLargeFiles()
    {
        QTemporaryFile file;
        QVERIFY(file.open());
        const QString cfi = "epubcfi(/6/4!/4/2/1:0)";
        QVERIFY(file.write("invalid") > 0);
        QVERIFY(file.flush());
        QVERIFY(readerbook::locate(file.fileName(), cfi).cfi.isEmpty());
        QVERIFY(file.resize(17 * 1024 * 1024));
        QVERIFY(readerbook::locate(file.fileName(), cfi).cfi.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestReaderBook)
#include "tst_readerbook.moc"
