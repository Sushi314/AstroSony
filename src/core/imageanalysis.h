#pragma once

#include <QImage>
#include <array>
#include <span>

namespace AstroSony {

struct RawFrame;

// These routines have no QObject or shared state and may run in a worker.
// Linear samples must be normalized against the sensor black and white levels;
// mosaic data is a single channel and is never silently treated as RGB.
struct ImageHistogram {
    std::array<quint64, 256> red{}, green{}, blue{}, luminance{};
    quint64 samples = 0;
    quint64 shadowClipped = 0;    // all channels at or below black
    quint64 highlightClipped = 0; // any channel at or above white
    bool monochrome = false;
    bool sampled = false;
};

struct DisplayStretch {
    double black = 0.0;
    double white = 1.0;
    // Input level mapped to 0.5 after black/white normalization.
    double midtone = 0.5;
    bool valid() const;
};

ImageHistogram imageHistogram(const QImage &image, quint64 maxSamples = 1000000);
ImageHistogram linearHistogram(std::span<const float> samples, int width, int height,
                               int channels, quint64 maxSamples = 1000000);
DisplayStretch automaticStretch(const ImageHistogram &histogram);
QImage stretchImage(const QImage &image, const DisplayStretch &stretch);
QImage stretchLinear(std::span<const float> samples, int width, int height,
                     int channels, const DisplayStretch &stretch);
// Sensor mosaic, normalized for display and histograms using LibRaw's black
// and white levels. These functions never alter the original 16-bit samples.
ImageHistogram rawHistogram(const RawFrame &frame, quint64 maxSamples = 1000000);
QImage stretchRaw(const RawFrame &frame, const DisplayStretch &stretch);

} // namespace AstroSony
