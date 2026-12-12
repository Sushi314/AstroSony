#include "app/imageviewer.h"

#include <QApplication>
#include <QWheelEvent>
#include <QtTest>

class TestImageViewer : public QObject {
    Q_OBJECT
private slots:
    void fitAndActualPixelsPreserveOriginal();
    void wheelZoomAndFit();
    void panKeepsOriginal();
    void starSelectionMapsDisplayedPixels();
};

void TestImageViewer::fitAndActualPixelsPreserveOriginal()
{
    ImageViewer viewer;
    viewer.resize(100, 100);
    QPixmap source(200, 100);
    source.fill(Qt::red);
    viewer.setPixmap(source);
    QCOMPARE(viewer.pixmap().size(), source.size());
    QVERIFY(viewer.isFitToWindow());
    QCOMPARE(viewer.zoomFactor(), 0.5);
    viewer.actualPixels();
    QVERIFY(!viewer.isFitToWindow());
    QCOMPARE(viewer.zoomFactor(), 1.0 / viewer.devicePixelRatioF());
    QCOMPARE(viewer.pixmap().toImage(), source.toImage());
    viewer.fitToWindow();
    QVERIFY(viewer.isFitToWindow());
    QCOMPARE(viewer.pixmap().size(), source.size());
}

void TestImageViewer::wheelZoomAndFit()
{
    ImageViewer viewer;
    viewer.resize(100, 100);
    QPixmap source(200, 100);
    source.fill(Qt::blue);
    viewer.setPixmap(source);
    QWheelEvent wheel(QPointF(50, 50), QPointF(50, 50), {}, QPoint(0, 120),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(&viewer, &wheel);
    QVERIFY(wheel.isAccepted());
    QVERIFY(!viewer.isFitToWindow());
    QVERIFY(viewer.zoomFactor() > 0.5);
    QCOMPARE(viewer.pixmap().toImage(), source.toImage());
    viewer.fitToWindow();
    QCOMPARE(viewer.zoomFactor(), 0.5);
}

void TestImageViewer::panKeepsOriginal()
{
    ImageViewer viewer;
    viewer.resize(100, 100);
    QPixmap source(200, 200);
    source.fill(Qt::green);
    viewer.setPixmap(source);
    viewer.actualPixels();
    QTest::mousePress(&viewer, Qt::LeftButton, Qt::NoModifier, QPoint(40, 40));
    QTest::mouseMove(&viewer, QPoint(55, 55));
    QTest::mouseRelease(&viewer, Qt::LeftButton, Qt::NoModifier, QPoint(55, 55));
    QCOMPARE(viewer.pixmap().toImage(), source.toImage());
    QVERIFY(!viewer.isFitToWindow());
}

void TestImageViewer::starSelectionMapsDisplayedPixels()
{
    ImageViewer viewer;
    viewer.resize(100, 100);
    QPixmap source(200, 100);
    source.fill(Qt::black);
    viewer.setPixmap(source);
    QSignalSpy selected(&viewer, &ImageViewer::starSelected);
    viewer.setStarSelectionEnabled(true);
    QTest::mouseClick(&viewer, Qt::LeftButton, Qt::NoModifier, QPoint(50, 50));
    QCOMPARE(selected.size(), 1);
    QCOMPARE(selected.first().first().toPoint(), QPoint(100, 50));
    QTest::mouseClick(&viewer, Qt::LeftButton, Qt::NoModifier, QPoint(50, 5));
    QCOMPARE(selected.size(), 1);
    viewer.zoomTo(QPointF(100, 50), 2);
    QCOMPARE(viewer.zoomFactor(), 2.0);
    QCOMPARE(viewer.pixmap().toImage(), source.toImage());
}

QTEST_MAIN(TestImageViewer)
#include "test_imageviewer.moc"
