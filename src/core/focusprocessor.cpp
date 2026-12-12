#include "focusprocessor.h"
#include <QMetaObject>
#include <vector>

namespace AstroSony {
FocusProcessor::FocusProcessor(QObject *parent) : QObject(parent)
{
    auto *worker = new QObject;
    worker->moveToThread(&thread_);
    connect(&thread_, &QThread::finished, worker, &QObject::deleteLater);
    connect(this, &FocusProcessor::requested, worker,
            [this](const QImage &image, RawFramePtr raw, QPoint point, const QString &source, quint64 generation) {
        constexpr int side = 64;
        const int bin = raw ? 2 : 1;
        const int width = raw ? raw->width : image.width();
        const int height = raw ? raw->height : image.height();
        const int left = point.x() - side * bin / 2;
        const int top = point.y() - side * bin / 2;
        FocusMeasurement result;
        if (left < 0 || top < 0 || left + side * bin > width || top + side * bin > height) {
            result.reason = tr("Star is too close to the image boundary");
        } else if (raw && (!raw->whiteLevel || raw->pixels.size() != qsizetype(raw->width) * raw->height)) {
            result.reason = tr("RAW sensor levels or dimensions are unavailable");
        } else {
            std::vector<float> pixels(side * side);
            for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) {
                if (raw) {
                    double sum = 0;
                    bool saturated = false;
                    for (int dy = 0; dy < 2; ++dy) for (int dx = 0; dx < 2; ++dx) {
                        const auto value = raw->pixels[(top + 2 * y + dy) * width + left + 2 * x + dx];
                        saturated |= value >= raw->whiteLevel;
                        sum += value;
                    }
                    pixels[y * side + x] = saturated ? 1.0f : float(sum / (4.0 * raw->whiteLevel));
                } else {
                    const auto rgb = image.pixel(left + x, top + y);
                    // A clipped colour channel is saturated even when its
                    // grayscale average falls below the clipping threshold.
                    pixels[y * side + x] = (qRed(rgb) >= 250 || qGreen(rgb) >= 250 || qBlue(rgb) >= 250)
                                              ? 1.0f : float(qGray(rgb)) / 255.0f;
                }
            }
            result = measureFocus(pixels, side, side, side / 2.0, side / 2.0, 12, raw ? 1.0f : 0.98f);
            if (result.valid && raw) { result.hfr *= 2; result.fwhm *= 2; }
        }
        QMetaObject::invokeMethod(this, [this, result, source, generation] {
            if (generation == generation_) emit ready(result, source);
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
    thread_.start();
}
FocusProcessor::~FocusProcessor() { thread_.quit(); thread_.wait(); }
void FocusProcessor::measure(const QImage &image, RawFramePtr raw, QPoint position, const QString &source)
{ emit requested(image, std::move(raw), position, source, ++generation_); }
void FocusProcessor::cancel() { ++generation_; }
}
