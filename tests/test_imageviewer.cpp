#include "app/imageviewer.h"

#include <QPainter>
#include <QtTest>

class TestImageViewer : public QObject {
    Q_OBJECT
private slots:
    void fittedPercentages_data();
    void fittedPercentages();
    void resizeRecalculatesFit();
    void panKeepsOriginal();
    void crosshairStaysAtViewerCenter();
    void peakingOverlayTracksImage();
};

void TestImageViewer::fittedPercentages_data()
{
    QTest::addColumn<int>("percent");
    for (const int percent : {50, 75, 100, 150, 200, 300, 400, 600, 800})
        QTest::newRow(qPrintable(QString::number(percent))) << percent;
}

void TestImageViewer::fittedPercentages()
{
    QFETCH(int, percent);
    ImageViewer viewer;
    viewer.resize(100, 100);
    QPixmap source(200, 100);
    source.fill(Qt::red);
    viewer.setPixmap(source);
    QCOMPARE(viewer.scalePercent(), 100);
    viewer.setScalePercent(percent);
    QCOMPARE(viewer.scalePercent(), percent);
    QCOMPARE(viewer.zoomFactor(), 0.5 * percent / 100.0);
    QCOMPARE(viewer.pixmap().toImage(), source.toImage());
}

void TestImageViewer::resizeRecalculatesFit()
{
    ImageViewer viewer;
    viewer.resize(100, 100);
    QPixmap source(200, 100);
    source.fill(Qt::red);
    viewer.setPixmap(source);
    viewer.setScalePercent(200);
    QCOMPARE(viewer.zoomFactor(), 1.0);
    viewer.resize(200, 200);
    QCOMPARE(viewer.zoomFactor(), 2.0);
    viewer.setScalePercent(100);
    QCOMPARE(viewer.zoomFactor(), 1.0);
}

void TestImageViewer::panKeepsOriginal()
{
    ImageViewer viewer;
    viewer.resize(100, 100);
    QPixmap source(200, 200);
    source.fill(Qt::black);
    {
        QPainter painter(&source);
        painter.fillRect(100, 0, 100, 200, Qt::red);
    }
    viewer.setPixmap(source);
    viewer.setScalePercent(200);
    viewer.show();
    QVERIFY(QTest::qWaitForWindowExposed(&viewer));
    const QImage before = viewer.grab().toImage();
    QTest::mousePress(&viewer, Qt::LeftButton, Qt::NoModifier, QPoint(40, 40));
    QTest::mouseMove(&viewer, QPoint(60, 40));
    QTest::mouseRelease(&viewer, Qt::LeftButton, Qt::NoModifier, QPoint(60, 40));
    const QImage after = viewer.grab().toImage();
    QVERIFY(before != after);
    QCOMPARE(viewer.pixmap().toImage(), source.toImage());
    QCOMPARE(viewer.scalePercent(), 200);
}

void TestImageViewer::crosshairStaysAtViewerCenter()
{
    ImageViewer viewer;
    viewer.resize(200, 160);
    QPixmap source(300, 300);
    source.fill(Qt::black);
    viewer.setPixmap(source);
    viewer.setCrosshairVisible(true);
    viewer.show();
    QVERIFY(QTest::qWaitForWindowExposed(&viewer));
    const auto crosshairAtCenter = [&viewer] {
        QImage rendered(viewer.size(), QImage::Format_ARGB32_Premultiplied);
        rendered.fill(Qt::transparent);
        viewer.render(&rendered);
        const QPoint center = viewer.contentsRect().center();
        // Both arms are visible at the viewer center, independent of image position.
        const QColor horizontal = rendered.pixelColor(center + QPoint(8, 1));
        const QColor vertical = rendered.pixelColor(center + QPoint(1, 8));
        return horizontal.red() > 80 && vertical.red() > 80;
    };
    QVERIFY(crosshairAtCenter());
    viewer.setScalePercent(400);
    QTest::mousePress(&viewer, Qt::LeftButton, Qt::NoModifier, QPoint(80, 60));
    QTest::mouseMove(&viewer, QPoint(120, 100));
    QTest::mouseRelease(&viewer, Qt::LeftButton, Qt::NoModifier, QPoint(120, 100));
    QVERIFY(crosshairAtCenter());
    viewer.resize(240, 180);
    QVERIFY(crosshairAtCenter());
    viewer.setCrosshairVisible(false);
    QVERIFY(!crosshairAtCenter());
    QCOMPARE(viewer.pixmap().toImage(), source.toImage());
}

void TestImageViewer::peakingOverlayTracksImage()
{
    ImageViewer viewer;
    viewer.resize(100, 100);
    QPixmap source(100, 100);
    source.fill(Qt::black);
    viewer.setPixmap(source);
    viewer.setScalePercent(200);
    QImage overlay(100, 100, QImage::Format_ARGB32_Premultiplied);
    overlay.fill(Qt::transparent);
    {
        QPainter painter(&overlay);
        painter.fillRect(QRect(60, 60, 10, 10), QColor(255, 0, 0, 255));
    }
    viewer.setPeakingOverlay(overlay);
    viewer.show();
    QVERIFY(QTest::qWaitForWindowExposed(&viewer));
    const auto render = [&viewer] {
        QImage result(viewer.size(), QImage::Format_ARGB32_Premultiplied);
        result.fill(Qt::transparent);
        viewer.render(&result);
        return result;
    };
    const QPoint center = QRectF(viewer.contentsRect()).center().toPoint();
    const QPoint beforePan = center + QPoint(24, 24);
    const QPoint afterPan = beforePan + QPoint(20, 0);
    QImage frame = render();
    QCOMPARE(frame.pixelColor(beforePan), QColor(Qt::red));
    QCOMPARE(frame.pixelColor(20, 20), QColor(Qt::black));
    QTest::mousePress(&viewer, Qt::LeftButton, Qt::NoModifier, QPoint(40, 40));
    QTest::mouseMove(&viewer, QPoint(60, 40));
    QTest::mouseRelease(&viewer, Qt::LeftButton, Qt::NoModifier, QPoint(60, 40));
    frame = render();
    QCOMPARE(frame.pixelColor(beforePan), QColor(Qt::black));
    QCOMPARE(frame.pixelColor(afterPan), QColor(Qt::red));
    QCOMPARE(viewer.pixmap().toImage(), source.toImage());
    viewer.clearPeakingOverlay();
    QCOMPARE(render().pixelColor(afterPan), QColor(Qt::black));
    viewer.setPeakingOverlay(overlay);
    QImage mismatched(1, 1, QImage::Format_ARGB32);
    mismatched.fill(Qt::red);
    viewer.setPeakingOverlay(mismatched);
    QCOMPARE(render().pixelColor(afterPan), QColor(Qt::black));
    overlay.fill(Qt::white);
    viewer.setPeakingOverlay(overlay);
    viewer.setCrosshairVisible(true);
    const QColor crosshair = render().pixelColor(viewer.contentsRect().center() + QPoint(8, 1));
    QVERIFY(crosshair.red() > crosshair.blue()); // Crosshair is painted over peaking.
    QCOMPARE(viewer.pixmap().toImage(), source.toImage());
}

QTEST_MAIN(TestImageViewer)
#include "test_imageviewer.moc"
