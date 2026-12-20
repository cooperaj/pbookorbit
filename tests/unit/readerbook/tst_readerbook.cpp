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
        QCOMPARE(checked.percentage, expected.percentage);
        for (const auto &bad : {QString(withIds).replace("section-a", "other"),
                                QString(withIds).replace("part-b", "section-a"),
                                QString(withIds).replace("/1:", "/1[part-b]:"),
                                QString(withIds).replace(":0", ":3"),
                                QString(withIds).replace("part-b", "part-b;extra"),
                                QString(withIds).replace("/4/4[", "/2/4[")})
            QVERIFY2(readerbook::locate(epub, bad).cfi.isEmpty(), qPrintable(bad));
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
