#include "core/focuspeaking.h"

#include <QtTest>

using AstroSony::FocusPeaking;

class FocusPeakingTest : public QObject {
    Q_OBJECT
private slots:
    void highlightsEdgesWithoutChangingSource();
    void cancelsAndCoalesces();
};

void FocusPeakingTest::highlightsEdgesWithoutChangingSource()
{
    QImage flat(80, 60, QImage::Format_RGB32);
    flat.fill(Qt::black);
    const auto noEdges = FocusPeaking::overlay(flat);
    QCOMPARE(qAlpha(noEdges.pixel(40, 30)), 0);
    for (int y = 0; y < flat.height(); ++y)
        for (int x = 40; x < flat.width(); ++x) flat.setPixelColor(x, y, Qt::white);
    const QImage before = flat.copy();
    const auto edges = FocusPeaking::overlay(flat);
    QCOMPARE(flat, before);
    QVERIFY(qAlpha(edges.pixel(39, 30)) > 0 || qAlpha(edges.pixel(40, 30)) > 0);
    QCOMPARE(qAlpha(edges.pixel(20, 30)), 0);
    QVERIFY(FocusPeaking::overlay(QImage()).isNull());
}

void FocusPeakingTest::cancelsAndCoalesces()
{
    FocusPeaking peaking;
    QSignalSpy ready(&peaking, &FocusPeaking::ready);
    QImage image(800, 600, QImage::Format_RGB32);
    image.fill(Qt::black);
    peaking.request(image);
    peaking.cancel();
    QTest::qWait(100);
    QCOMPARE(ready.size(), 0);
    for (int i = 0; i < 10; ++i) peaking.request(image);
    QTRY_VERIFY_WITH_TIMEOUT(!ready.isEmpty(), 3000);
    QVERIFY(ready.size() <= 2);
}

QTEST_GUILESS_MAIN(FocusPeakingTest)
#include "test_focuspeaking.moc"
