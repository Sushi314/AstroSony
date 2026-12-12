#include "core/capturesequence.h"
#include <QtTest>

using AstroSony::CaptureSequence;

class CaptureSequenceTest : public QObject {
    Q_OBJECT
private slots:
    void waitsForTransferAndDelay();
    void failureAndStopNeverRetry();
    void interruptionNeverResumes();
};

void CaptureSequenceTest::waitsForTransferAndDelay()
{
    CaptureSequence sequence;
    QSignalSpy requests(&sequence, &CaptureSequence::captureRequested);
    QSignalSpy finished(&sequence, &CaptureSequence::finished);
    QVERIFY(sequence.start(2, 80, 100));
    QCOMPARE(requests.size(), 1);
    QTest::qWait(120);
    QCOMPARE(requests.size(), 1); // Exposure duration alone never starts another frame.
    sequence.captureResult(true);
    QTest::qWait(30);
    QCOMPARE(requests.size(), 1);
    QTRY_COMPARE(requests.size(), 2);
    sequence.captureResult(true);
    QCOMPARE(finished.size(), 1);
    QVERIFY(finished.at(0).at(0).toBool());
}

void CaptureSequenceTest::failureAndStopNeverRetry()
{
    CaptureSequence sequence;
    QSignalSpy requests(&sequence, &CaptureSequence::captureRequested);
    QSignalSpy cancel(&sequence, &CaptureSequence::cancelRequested);
    QSignalSpy finished(&sequence, &CaptureSequence::finished);
    QVERIFY(sequence.start(3, 10, 5));
    sequence.captureResult(false);
    QTest::qWait(30);
    QCOMPARE(requests.size(), 1);
    QVERIFY(!finished.last().at(0).toBool());
    QVERIFY(sequence.start(3, 10, 5));
    sequence.stop();
    QCOMPARE(cancel.size(), 1);
    sequence.captureResult(true);
    QTest::qWait(30);
    QCOMPARE(requests.size(), 2);
    QVERIFY(!sequence.active());
}

void CaptureSequenceTest::interruptionNeverResumes()
{
    CaptureSequence sequence;
    QSignalSpy requests(&sequence, &CaptureSequence::captureRequested);
    QVERIFY(sequence.start(3, 20, 10));
    sequence.captureResult(true);
    sequence.interrupted();
    QTest::qWait(50);
    QCOMPARE(requests.size(), 1);
    QVERIFY(!sequence.active());
}

QTEST_GUILESS_MAIN(CaptureSequenceTest)
#include "test_capturesequence.moc"
