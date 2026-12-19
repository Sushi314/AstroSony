#pragma once

#include "core/capturefilename.h"
#include <QByteArray>
#include <QPromise>
#include <QString>

namespace AstroSony::Indi {

// ILCE-7M4 full-frame profile. LibRaw active area differs from Sony's JPEG.
// Approximate square pitch from Sony's 35.9 mm / 7008 specification.
constexpr double pitch = 5.12;
constexpr int rawWidth = 7028, rawHeight = 4688;
constexpr int jpegWidth = 7008, jpegHeight = 4672;

struct Exposure {
    QString path;
    qint64 startUtcMs = 0;
    double seconds = 0;
    int iso = 0;
    bool raw = true;
    CaptureFrameType type = CaptureFrameType::Light;
};

struct Image {
    QByteArray fits;
    QString error;
};

void encode(QPromise<Image> &job, const Exposure &exposure);

} // namespace AstroSony::Indi
