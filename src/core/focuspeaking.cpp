#include "focuspeaking.h"

#include <QtGlobal>
#include <utility>

namespace AstroSony {

FocusPeaking::FocusPeaking(QObject *parent) : QObject(parent)
{
    auto *worker = new QObject;
    worker->moveToThread(&thread_);
    connect(&thread_, &QThread::finished, worker, &QObject::deleteLater);
    connect(this, &FocusPeaking::process, worker, [this](const QImage &frame, quint64 epoch) {
        const QImage result = overlay(frame);
        QMetaObject::invokeMethod(this, [this, frame, result, epoch] {
            running_ = false;
            if (epoch == epoch_ && !result.isNull()) emit ready(frame, result);
            if (!pending_.isNull()) {
                const QImage next = std::move(pending_);
                pending_ = QImage();
                start(next);
            }
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
    thread_.start();
}

FocusPeaking::~FocusPeaking()
{
    thread_.quit();
    thread_.wait();
}

void FocusPeaking::request(const QImage &frame)
{
    if (frame.isNull()) return;
    if (running_) pending_ = frame;
    else start(frame);
}

void FocusPeaking::cancel()
{
    ++epoch_;
    pending_ = QImage();
}

void FocusPeaking::start(const QImage &frame)
{
    running_ = true;
    emit process(frame, epoch_);
}

QImage FocusPeaking::overlay(const QImage &frame)
{
    if (frame.isNull()) return {};
    // Bound per-frame work and memory even if an unexpectedly large frame is
    // received. The returned transparent overlay is mapped to the source.
    const QSize size = (frame.width() > 640 || frame.height() > 480)
        ? frame.size().scaled(640, 480, Qt::KeepAspectRatio) : frame.size();
    if (size.width() < 3 || size.height() < 3) return {};
    const QImage grey = frame.scaled(size, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                            .convertToFormat(QImage::Format_Grayscale8);
    QImage result(size, QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::transparent);
    // Sobel magnitude on display luminance; this is a visual focusing aid,
    // not a sharpness measurement. A conservative threshold limits noise.
    for (int y = 1; y < size.height() - 1; ++y) {
        const auto *top = grey.constScanLine(y - 1);
        const auto *mid = grey.constScanLine(y);
        const auto *bottom = grey.constScanLine(y + 1);
        auto *out = reinterpret_cast<QRgb *>(result.scanLine(y));
        for (int x = 1; x < size.width() - 1; ++x) {
            const int gx = -top[x - 1] + top[x + 1] - 2 * mid[x - 1] + 2 * mid[x + 1]
                           - bottom[x - 1] + bottom[x + 1];
            const int gy = -top[x - 1] - 2 * top[x] - top[x + 1]
                           + bottom[x - 1] + 2 * bottom[x] + bottom[x + 1];
            if (qAbs(gx) + qAbs(gy) >= 240) out[x] = qPremultiply(qRgba(220, 48, 16, 220));
        }
    }
    return result.scaled(frame.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation);
}

} // namespace AstroSony
