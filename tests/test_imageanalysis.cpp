#include "core/imageanalysis.h"
#include "core/rawimageloader.h"
#include <QtTest>
#include <limits>

using namespace AstroSony;

class ImageAnalysisTest : public QObject {
    Q_OBJECT
private slots:
    void previewHistogramAndClipping();
    void linearHistogramAndInvalidSamples();
    void boundedSampling();
    void stretchIsNonDestructive();
    void autoStretchAndInvalidParameters();
    void sensorMosaicRemainsLinearAndUnchanged();
    void sampledMosaicRetainsAllCfaPositions();
    void largeRawLookupMatchesDirectRendering();
};

void ImageAnalysisTest::previewHistogramAndClipping()
{
    QImage image(3, 1, QImage::Format_RGB32);
    image.setPixel(0, 0, qRgb(0, 0, 0));
    image.setPixel(1, 0, qRgb(255, 10, 20));
    image.setPixel(2, 0, qRgb(50, 100, 200));
    const auto h = imageHistogram(image);
    QCOMPARE(h.samples, 3);
    QCOMPARE(h.shadowClipped, 1);
    QCOMPARE(h.highlightClipped, 1);
    QCOMPARE(h.red[255], 1);
    QCOMPARE(h.green[100], 1);
    QCOMPARE(h.blue[200], 1);
    QVERIFY(!h.sampled);
    QVERIFY(!h.monochrome);
}

void ImageAnalysisTest::linearHistogramAndInvalidSamples()
{
    const std::array<float, 5> mosaic{0.0f, 0.5f, 1.0f, std::numeric_limits<float>::quiet_NaN(), -0.1f};
    const auto h = linearHistogram(mosaic, 5, 1, 1, 0);
    QCOMPARE(h.samples, 4);
    QCOMPARE(h.shadowClipped, 2);
    QCOMPARE(h.highlightClipped, 1);
    QVERIFY(h.monochrome);
    QCOMPARE(linearHistogram(mosaic, 2, 2, 3).samples, 0);
}

void ImageAnalysisTest::boundedSampling()
{
    QImage image(100, 100, QImage::Format_RGB32);
    image.fill(Qt::gray);
    const auto h = imageHistogram(image, 200);
    QVERIFY(h.sampled);
    QCOMPARE(h.samples, 200);
    QCOMPARE(imageHistogram(image, 0).samples, 10000);
}

void ImageAnalysisTest::stretchIsNonDestructive()
{
    QImage image(3, 1, QImage::Format_RGB32);
    image.setPixel(0, 0, qRgb(64, 64, 64));
    image.setPixel(1, 0, qRgb(128, 128, 128));
    image.setPixel(2, 0, qRgb(255, 255, 255));
    const QImage original = image.copy();
    const QImage output = stretchImage(image, {0, 1, 0.25});
    QCOMPARE(image, original);
    QVERIFY(qAbs(qRed(output.pixel(0, 0)) - 128) <= 1);
    QCOMPARE(qRed(output.pixel(2, 0)), 255);
    const std::array<float, 2> pixels{0.25f, 1.0f};
    const auto rendered = stretchLinear(pixels, 2, 1, 1, {0, 1, 0.25});
    QCOMPARE(pixels[0], 0.25f);
    QCOMPARE(qRed(rendered.pixel(0, 0)), 128);
    QCOMPARE(qRed(rendered.pixel(1, 0)), 255);
}

void ImageAnalysisTest::autoStretchAndInvalidParameters()
{
    std::array<float, 100> image{};
    for (int i = 0; i < 100; ++i) image[i] = float(i) / 100;
    const auto s = automaticStretch(linearHistogram(image, 100, 1, 1));
    QVERIFY(s.valid());
    QVERIFY(s.midtone < 0.5);
    const DisplayStretch invalid{0.7, 0.5, 0.5};
    QVERIFY(!invalid.valid());
    QVERIFY(stretchLinear(image, 100, 1, 1, invalid).isNull());
    QVERIFY(stretchLinear(image, 1000, 1, 1, {}).isNull());
}

void ImageAnalysisTest::sensorMosaicRemainsLinearAndUnchanged()
{
    RawFrame frame;
    frame.width = frame.height = 2;
    frame.blackLevel = 100;
    frame.whiteLevel = 1100;
    frame.channelBlack[1] = 100;
    frame.cfa = QByteArray("\0\1\1\0", 4);
    frame.pixels = {100, 650, 1100, 600};
    const auto original = frame.pixels;
    const auto histogram = rawHistogram(frame, 0);
    QVERIFY(histogram.monochrome);
    QCOMPARE(histogram.samples, 4);
    QCOMPARE(histogram.shadowClipped, 1);
    QCOMPARE(histogram.highlightClipped, 1);
    const auto display = stretchRaw(frame, {});
    QCOMPARE(display.format(), QImage::Format_Grayscale8);
    QCOMPARE(display.pixelColor(0, 0).red(), 0);
    QCOMPARE(display.pixelColor(1, 0).red(), 128);
    QCOMPARE(display.pixelColor(0, 1).red(), 255);
    QCOMPARE(display.pixelColor(1, 1).red(), 128);
    QCOMPARE(frame.pixels, original);
    frame.whiteLevel = 200;
    QVERIFY(stretchRaw(frame, {}).isNull());
    QCOMPARE(rawHistogram(frame).samples, 0);
}

void ImageAnalysisTest::sampledMosaicRetainsAllCfaPositions()
{
    RawFrame frame;
    frame.width = frame.height = 8;
    frame.blackLevel = 0;
    frame.whiteLevel = 1000;
    frame.cfa = QByteArray("\0\1\1\2", 4);
    frame.pixels.resize(64);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x)
            frame.pixels[y * 8 + x] = ((y & 1) == 0 && (x & 1) == 0) ? 0 : 1000;
    const auto h = rawHistogram(frame, 16);
    QVERIFY(h.sampled);
    QCOMPARE(h.samples, 16);
    QCOMPARE(h.shadowClipped, 4);
    QCOMPARE(h.highlightClipped, 12);
    QCOMPARE(rawHistogram(frame, 0).samples, 64);
    QVERIFY(rawHistogram(frame, 3).samples <= 3);
    // Odd dimensions must never skip the last row or column in a full scan.
    frame.width = 7;
    frame.height = 9;
    QCOMPARE(rawHistogram(frame, 0).samples, 63);
}

void ImageAnalysisTest::largeRawLookupMatchesDirectRendering()
{
    RawFrame frame;
    frame.width = frame.height = 256;
    frame.blackLevel = 500;
    frame.whiteLevel = 16000;
    frame.channelBlack[1] = 100;
    frame.cfa = QByteArray("\0\1\1\0", 4);
    frame.pixels.resize(65536);
    for (int i = 0; i < frame.pixels.size(); ++i) frame.pixels[i] = quint16(i);
    const DisplayStretch stretch{0.1, 0.8, 0.25};
    const auto large = stretchRaw(frame, stretch);
    QVERIFY(!large.isNull());
    // Cropping to one row takes the direct path with identical CFA parity.
    frame.height = 1;
    const auto direct = stretchRaw(frame, stretch);
    for (int x = 0; x < frame.width; ++x)
        QCOMPARE(large.pixelColor(x, 0), direct.pixelColor(x, 0));
}

QTEST_MAIN(ImageAnalysisTest)
#include "test_imageanalysis.moc"
