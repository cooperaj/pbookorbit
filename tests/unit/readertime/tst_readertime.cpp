#include "core/readertime.h"

#include <QTest>

// Time observed while a native reader task is active.
class TestReaderTime : public QObject
{
    Q_OBJECT

    const QString a = "epubcfi(/6/4!/4/22/1:0)";
    const QString b = "epubcfi(/6/4!/4/32/1:442)";
    const QString c = "epubcfi(/6/4!/4/36/3:495)";

private slots:
    void countsOnlyConfirmedActiveTimeAndUsesTheClosingPosition()
    {
        ReaderTime clock;
        QVERIFY(!clock.observe(0, 0, false, a));
        QVERIFY(!clock.observe(3000, 3000, true, c));
        QVERIFY(!clock.observe(6000, 5999, true, c));
        const auto first = clock.observe(9000, 9000, false, b);
        QVERIFY(first);
        QCOMPARE(first->startMs, 3000);
        QCOMPARE(first->endMs, 6000);
        QCOMPARE(first->startPosition, c);
        QCOMPARE(first->endPosition, b);
        QVERIFY(!clock.observe(12000, 12000, false, a));
        QVERIFY(!clock.observe(15000, 15000, true, b));
        QVERIFY(!clock.observe(18000, 18000, true, b));
        const auto second = clock.observe(21000, 21000, false, b);
        QVERIFY(second);
        QCOMPARE(second->startMs, 15000);
        QCOMPARE(second->endMs, 18000);
    }

    void restartsAfterDiscontinuity_data()
    {
        QTest::addColumn<int>("utc");
        QTest::addColumn<int>("awake");
        QTest::newRow("short sleep") << 15000 << 12000;
        QTest::newRow("long sleep") << 65900 << 12000;
        QTest::newRow("unobserved") << 30000 << 30000;
        QTest::newRow("wall clock correction") << 11000 << 12000;
        QTest::newRow("wall clock backwards") << 3000 << 12000;
        QTest::newRow("monotonic reset") << 12000 << 0;
    }

    void restartsAfterDiscontinuity()
    {
        QFETCH(int, utc);
        QFETCH(int, awake);
        ReaderTime clock;
        QVERIFY(!clock.observe(6000, 6000, true, a));
        QVERIFY(!clock.observe(9000, 9000, true, b));
        const auto before = clock.observe(utc, awake, true, c);
        QVERIFY(before);
        QCOMPARE(before->endMs, 9000);
        QCOMPARE(before->endPosition, b);
        QVERIFY(!clock.observe(utc + 3000, awake + 3000, true, c));
        const auto after = clock.observe(utc + 6000, awake + 6000, false, c);
        QVERIFY(after);
        QCOMPARE(after->startMs, utc);
        QCOMPARE(after->endMs, utc + 3000);
        QCOMPARE(after->startPosition, c);
    }

    void breaksAtUnknownPositions()
    {
        for (const auto *invalid : {"", "unknown", "epubcfi(/6/3!/4/2/1)", "epubcfi(/6/4!/4/2/2)",
                                    "epubcfi(/6/4!/4/2/1:0[text])", "pbr:/webkit?##epubcfi(/6/4!/4/2/1)"}) {
            ReaderTime clock;
            QVERIFY(!clock.observe(0, 0, true, a));
            QVERIFY(!clock.observe(3000, 3000, true, b));
            const auto ended = clock.observe(6000, 6000, true, invalid);
            QVERIFY2(ended.has_value(), invalid);
            QCOMPARE(ended->endPosition, b);
            QCOMPARE(ended->endMs, 3000);
            QVERIFY(!clock.observe(9000, 9000, true, c));
            QVERIFY(!clock.observe(12000, 12000, false, c));
        }
    }

    void ignoresMissingClocksAndSingleSamples()
    {
        ReaderTime clock;
        QVERIFY(!clock.observe(0, -1, true, a));
        QVERIFY(!clock.observe(3000, 3000, true, a));
        QVERIFY(!clock.observe(-1, 6000, true, b));
        QVERIFY(!clock.observe(9000, 9000, true, c));
        QVERIFY(!clock.observe(12000, 12000, false, b));
    }
};

QTEST_GUILESS_MAIN(TestReaderTime)
#include "tst_readertime.moc"
