#include "core/focusmeasurement.h"
#include "core/focusprocessor.h"
#include <QtTest>
#include <cmath>
#include <limits>
#include <vector>

using AstroSony::measureFocus;
namespace {
constexpr int size = 101;
std::vector<float> gaussian(double sigma, double centerX = 50.0, double centerY = 50.0,
                            double amplitude = 1000.0, double background = 100.0)
{
    std::vector<float> values(size * size);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const double distance2 = (x - centerX) * (x - centerX) + (y - centerY) * (y - centerY);
            values[y * size + x] = static_cast<float>(background + amplitude * std::exp(-distance2 / (2 * sigma * sigma)));
        }
    return values;
}
}

class FocusMeasurementTest : public QObject {
    Q_OBJECT
private slots:
    void gaussianWidths();
    void offsetAndNoise();
    void refusesSaturationAndBoundary();
    void refusesInsufficientOrInvalidSignal();
    void refusesHotPixel();
    void rejectsSingleClippedColourChannel();
};

void FocusMeasurementTest::gaussianWidths()
{
    // A circular Gaussian has HFR = sigma * sqrt(2 ln 2) and
    // FWHM = 2 sigma * sqrt(2 ln 2). Discrete pixel sampling limits precision.
    for (double sigma : {1.5, 2.0, 3.0}) {
        const auto values = gaussian(sigma);
        const auto result = measureFocus(values, size, size, 50, 50, 14, 65535);
        QVERIFY2(result.valid, qPrintable(result.reason));
        const double expectedHfr = sigma * std::sqrt(2 * std::log(2.0));
        QVERIFY2(std::abs(result.hfr - expectedHfr) < 0.6, qPrintable(QString("HFR %1 expected %2").arg(result.hfr).arg(expectedHfr)));
        QVERIFY2(std::abs(result.fwhm - 2 * expectedHfr) < 0.7, qPrintable(QString("FWHM %1 expected %2").arg(result.fwhm).arg(2 * expectedHfr)));
    }
}

void FocusMeasurementTest::offsetAndNoise()
{
    auto values = gaussian(2.2, 50.35, 49.7);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
            values[y * size + x] += static_cast<float>(((x * 17 + y * 29) % 11) - 5);
    const auto result = measureFocus(values, size, size, 50, 50, 12, 65535);
    QVERIFY2(result.valid, qPrintable(result.reason));
    QVERIFY(std::abs(result.centroidX - 50.35) < 0.4);
    QVERIFY(std::abs(result.centroidY - 49.7) < 0.4);
    QVERIFY(std::abs(result.fwhm - 2.2 * 2.35482) < 0.8);
}

void FocusMeasurementTest::refusesSaturationAndBoundary()
{
    auto values = gaussian(2);
    QVERIFY(!measureFocus(values, size, size, 50, 50, 10, 1000).valid);
    QVERIFY(!measureFocus(values, size, size, 10, 10, 10, 65535).valid);
    QVERIFY(!measureFocus(values, size, size, 83, 50, 10, 65535).valid);
}

void FocusMeasurementTest::refusesInsufficientOrInvalidSignal()
{
    std::vector<float> blank(size * size, 100);
    QVERIFY(!measureFocus(blank, size, size, 50, 50, 10, 65535).valid);
    auto noisy = gaussian(2, 50, 50, 4);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
            noisy[y * size + x] += static_cast<float>(((x * 17 + y * 29) % 11) - 5);
    QVERIFY(!measureFocus(noisy, size, size, 50, 50, 10, 65535).valid);
    auto values = gaussian(2);
    values[50 * size + 50] = std::numeric_limits<float>::quiet_NaN();
    QVERIFY(!measureFocus(values, size, size, 50, 50, 10, 65535).valid);
    QVERIFY(!measureFocus(values, size, size, 50, 50, 10, 0).valid);
    values.pop_back();
    QVERIFY(!measureFocus(values, size, size, 50, 50, 10, 65535).valid);
}

void FocusMeasurementTest::refusesHotPixel()
{
    std::vector<float> values(size * size, 100.0f);
    values[50 * size + 50] = 1000.0f;
    const auto result = measureFocus(values, size, size, 50, 50, 10, 65535);
    QVERIFY(!result.valid);
    QVERIFY(result.reason.contains("hot pixel"));
}

void FocusMeasurementTest::rejectsSingleClippedColourChannel()
{
    QImage image(101, 101, QImage::Format_RGB32);
    const auto values = gaussian(2, 50, 50, 100, 20);
    for (int y = 0; y < 101; ++y) for (int x = 0; x < 101; ++x) {
        const int v = qBound(0, int(values[y * 101 + x]), 249);
        image.setPixel(x, y, qRgb(v, v, v));
    }
    image.setPixel(50, 50, qRgb(255, 100, 100));
    AstroSony::FocusProcessor processor;
    bool received = false;
    AstroSony::FocusMeasurement result;
    connect(&processor, &AstroSony::FocusProcessor::ready, this,
            [&](const auto &value, const QString &) { result = value; received = true; });
    processor.measure(image, {}, QPoint(50, 50), QStringLiteral("Preview"));
    QTRY_VERIFY_WITH_TIMEOUT(received, 3000);
    QVERIFY(!result.valid);
    QVERIFY(result.reason.contains(QStringLiteral("saturated")));
}

QTEST_GUILESS_MAIN(FocusMeasurementTest)
#include "test_focusmeasurement.moc"
