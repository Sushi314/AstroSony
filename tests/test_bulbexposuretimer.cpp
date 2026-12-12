#include "core/bulbexposuretimer.h"

#include <QElapsedTimer>
#include <QtTest>

using AstroSony::BulbExposureTimer;

class TestBulbExposureTimer : public QObject {
    Q_OBJECT
private slots:
    void elapsedAndDeadline();
    void cancelOnlyReleasesOnce();
    void invalidAndRepeatedStart();
    void progressCanCancel();
    void restartDuringProgressIsNotTerminatedByOldDeadline();
};

void TestBulbExposureTimer::elapsedAndDeadline()
{
    BulbExposureTimer timer;
    QElapsedTimer clock;
    clock.start();
    int releases = 0;
    bool cancelled = true;
    qint64 lastElapsed = -1;
    qint64 lastRemaining = 0;
    QVERIFY(timer.start(240, [&](qint64 elapsed, qint64 remaining) {
        QVERIFY(elapsed >= lastElapsed);
        lastElapsed = elapsed;
        lastRemaining = remaining;
    }, [&](bool wasCancelled) { ++releases; cancelled = wasCancelled; }));
    QTRY_COMPARE_WITH_TIMEOUT(releases, 1, 1500);
    QVERIFY(clock.elapsed() >= 240);
    QCOMPARE(lastElapsed, 240);
    QCOMPARE(lastRemaining, 0);
    QVERIFY(!cancelled);
    QVERIFY(!timer.active());
}

void TestBulbExposureTimer::cancelOnlyReleasesOnce()
{
    BulbExposureTimer timer;
    int releases = 0;
    bool cancelled = false;
    QVERIFY(timer.start(1000, {}, [&](bool value) { ++releases; cancelled = value; }));
    timer.cancel();
    timer.cancel();
    QTest::qWait(120);
    QCOMPARE(releases, 1);
    QVERIFY(cancelled);
    QVERIFY(!timer.active());
}

void TestBulbExposureTimer::invalidAndRepeatedStart()
{
    BulbExposureTimer timer;
    QVERIFY(!timer.start(0, {}, [](bool) {}));
    QVERIFY(!timer.start(100, {}, {}));
    int releases = 0;
    QVERIFY(timer.start(1000, {}, [&](bool) { ++releases; }));
    QVERIFY(!timer.start(1000, {}, [](bool) {}));
    timer.cancel();
    QCOMPARE(releases, 1);
    QVERIFY(timer.start(1000, {}, [&](bool) { ++releases; }));
    timer.cancel();
    QCOMPARE(releases, 2);
}

void TestBulbExposureTimer::progressCanCancel()
{
    BulbExposureTimer timer;
    int releases = 0;
    bool cancelled = false;
    QVERIFY(timer.start(1000, [&](qint64 elapsed, qint64) {
        if (elapsed > 0) timer.cancel();
    }, [&](bool value) { ++releases; cancelled = value; }));
    QTRY_COMPARE_WITH_TIMEOUT(releases, 1, 1500);
    QVERIFY(cancelled);
}

void TestBulbExposureTimer::restartDuringProgressIsNotTerminatedByOldDeadline()
{
    BulbExposureTimer timer;
    int releases = 0;
    bool restarted = false;
    QVERIFY(timer.start(100, [&](qint64 elapsed, qint64) {
        if (elapsed == 100 && !restarted) {
            restarted = true;
            timer.cancel();
            QVERIFY(timer.start(1000, {}, [&](bool) { ++releases; }));
        }
    }, [&](bool) { ++releases; }));
    QTRY_VERIFY_WITH_TIMEOUT(restarted, 1500);
    QVERIFY(timer.active());
    QCOMPARE(releases, 1);
    timer.cancel();
    QCOMPARE(releases, 2);
}

QTEST_GUILESS_MAIN(TestBulbExposureTimer)
#include "test_bulbexposuretimer.moc"
