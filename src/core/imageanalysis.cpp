#include "imageanalysis.h"
#include "rawimageloader.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace AstroSony {
namespace {
double bounded(double v)
{
    return std::isfinite(v) ? std::clamp(v, 0.0, 1.0) : 0.0;
}
int bin(double v) { return std::clamp(int(bounded(v) * 255.0), 0, 255); }
void add(ImageHistogram &h, double r, double g, double b)
{
    // Invalid sensor values are skipped rather than reported as clipped black.
    if (!std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b)) return;
    ++h.red[bin(r)]; ++h.green[bin(g)]; ++h.blue[bin(b)];
    ++h.luminance[bin(0.2126 * r + 0.7152 * g + 0.0722 * b)];
    ++h.samples;
    if (r <= 0 && g <= 0 && b <= 0) ++h.shadowClipped;
    if (r >= 1 || g >= 1 || b >= 1) ++h.highlightClipped;
}
quint64 sampleStep(quint64 pixels, quint64 maxSamples)
{
    // Zero explicitly requests all pixels.
    return maxSamples == 0 || pixels <= maxSamples ? 1 : (pixels + maxSamples - 1) / maxSamples;
}
bool linearSizeValid(std::span<const float> data, int width, int height, int channels)
{
    if (width <= 0 || height <= 0 || (channels != 1 && channels != 3)) return false;
    const auto needed = quint64(width) * quint64(height) * quint64(channels);
    return needed <= data.size();
}
int transform(double value, const DisplayStretch &s, double exponent)
{
    value = std::clamp((value - s.black) / (s.white - s.black), 0.0, 1.0);
    return qRound(std::pow(value, exponent) * 255.0);
}
bool rawSizeValid(const RawFrame &f)
{
    if (f.width <= 0 || f.height <= 0 || quint64(f.width) * f.height > quint64(f.pixels.size())) return false;
    quint32 maxBlack = f.blackLevel;
    if (f.cfa.size() == 4) {
        for (int i = 0; i < 4; ++i) {
            const auto channel = static_cast<unsigned char>(f.cfa.at(i));
            if (channel > 3 || f.channelBlack[channel] > 65535 - std::min(f.blackLevel, quint32(65535))) return false;
            maxBlack = std::max(maxBlack, f.blackLevel + f.channelBlack[channel]);
        }
    }
    return f.whiteLevel > maxBlack && f.whiteLevel <= 65535;
}
double rawValue(const RawFrame &f, quint64 pixel)
{
    quint32 black = f.blackLevel;
    if (f.cfa.size() == 4) {
        const auto x = pixel % f.width, y = pixel / f.width;
        const auto channel = static_cast<unsigned char>(f.cfa.at((y % 2) * 2 + x % 2));
        black += f.channelBlack[channel];
    }
    return (double(f.pixels[qsizetype(pixel)]) - black) / (f.whiteLevel - black);
}
}

bool DisplayStretch::valid() const
{
    return std::isfinite(black) && std::isfinite(white) && std::isfinite(midtone)
        && black >= 0 && white <= 1 && black < white && midtone > 0 && midtone < 1;
}

ImageHistogram imageHistogram(const QImage &source, quint64 maxSamples)
{
    ImageHistogram h;
    if (source.isNull()) return h;
    const QImage image = source.convertToFormat(QImage::Format_RGB32);
    const quint64 pixels = quint64(image.width()) * image.height();
    const quint64 step = sampleStep(pixels, maxSamples);
    h.sampled = step > 1;
    for (quint64 p = 0; p < pixels; p += step) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(int(p / image.width())));
        const QRgb c = line[p % image.width()];
        add(h, qRed(c) / 255.0, qGreen(c) / 255.0, qBlue(c) / 255.0);
    }
    return h;
}

ImageHistogram linearHistogram(std::span<const float> data, int width, int height,
                               int channels, quint64 maxSamples)
{
    ImageHistogram h;
    if (!linearSizeValid(data, width, height, channels)) return h;
    h.monochrome = channels == 1;
    const quint64 pixels = quint64(width) * height;
    const quint64 step = sampleStep(pixels, maxSamples);
    h.sampled = step > 1;
    for (quint64 p = 0; p < pixels; p += step) {
        const auto i = size_t(p * channels);
        const double r = data[i], g = channels == 1 ? r : data[i + 1], b = channels == 1 ? r : data[i + 2];
        add(h, r, g, b);
    }
    return h;
}

DisplayStretch automaticStretch(const ImageHistogram &h)
{
    if (!h.samples) return {};
    const auto percentile = [&](double fraction) {
        const quint64 target = std::max<quint64>(1, quint64(std::ceil(h.samples * fraction)));
        quint64 n = 0;
        for (int i = 0; i < 256; ++i) if ((n += h.luminance[i]) >= target) return i;
        return 255;
    };
    const int low = percentile(0.005), high = percentile(0.9995);
    if (low >= high) return {}; // A uniform frame cannot define an automatic range.
    return {low / 255.0, std::min(1.0, (high + 1) / 255.0), 0.25};
}

QImage stretchImage(const QImage &source, const DisplayStretch &s)
{
    if (source.isNull() || !s.valid()) return {};
    const QImage input = source.convertToFormat(QImage::Format_RGB32);
    QImage result(input.size(), QImage::Format_RGB32);
    if (result.isNull()) return {};
    const double exponent = std::log(0.5) / std::log(s.midtone);
    for (int y = 0; y < input.height(); ++y) {
        auto *out = reinterpret_cast<QRgb *>(result.scanLine(y));
        const auto *in = reinterpret_cast<const QRgb *>(input.constScanLine(y));
        for (int x = 0; x < input.width(); ++x)
            out[x] = qRgb(transform(qRed(in[x]) / 255.0, s, exponent),
                          transform(qGreen(in[x]) / 255.0, s, exponent),
                          transform(qBlue(in[x]) / 255.0, s, exponent));
    }
    return result;
}

QImage stretchLinear(std::span<const float> data, int width, int height, int channels, const DisplayStretch &s)
{
    if (!linearSizeValid(data, width, height, channels) || !s.valid()) return {};
    QImage result(width, height, QImage::Format_RGB32);
    if (result.isNull()) return {};
    const double exponent = std::log(0.5) / std::log(s.midtone);
    for (int y = 0; y < height; ++y) {
        auto *out = reinterpret_cast<QRgb *>(result.scanLine(y));
        for (int x = 0; x < width; ++x) {
            const auto i = (size_t(y) * width + x) * channels;
            const double r = bounded(data[i]), g = channels == 1 ? r : bounded(data[i + 1]), b = channels == 1 ? r : bounded(data[i + 2]);
            out[x] = qRgb(transform(r, s, exponent), transform(g, s, exponent), transform(b, s, exponent));
        }
    }
    return result;
}

ImageHistogram rawHistogram(const RawFrame &f, quint64 maxSamples)
{
    ImageHistogram h;
    if (!rawSizeValid(f)) return h;
    h.monochrome = true;
    const quint64 pixels = quint64(f.width) * f.height;
    // Sampling a flat buffer at an even stride can select just one CFA colour.
    // Sample complete 2x2 tiles, keeping their sensor positions together.
    // Odd image edges may contribute fewer samples; maxSamples remains a cap.
    const quint64 tileColumns = (quint64(f.width) + 1) / 2;
    const quint64 tileRows = (quint64(f.height) + 1) / 2;
    const quint64 tiles = tileColumns * tileRows;
    const quint64 limit = maxSamples == 0 ? pixels : std::min(maxSamples, pixels);
    const quint64 tileBudget = std::max<quint64>(1, limit / 4);
    const quint64 step = limit == pixels ? 1 : sampleStep(tiles, tileBudget);
    for (quint64 tile = 0; tile < tiles && h.samples < limit; tile += step) {
        const quint64 x0 = (tile % tileColumns) * 2;
        const quint64 y0 = (tile / tileColumns) * 2;
        for (quint64 dy = 0; dy < 2 && y0 + dy < quint64(f.height) && h.samples < limit; ++dy) {
            for (quint64 dx = 0; dx < 2 && x0 + dx < quint64(f.width) && h.samples < limit; ++dx) {
                const quint64 p = (y0 + dy) * f.width + x0 + dx;
                const double value = rawValue(f, p);
                add(h, value, value, value);
            }
        }
    }
    h.sampled = h.samples < pixels;
    return h;
}

QImage stretchRaw(const RawFrame &f, const DisplayStretch &s)
{
    if (!rawSizeValid(f) || !s.valid()) return {};
    QImage result(f.width, f.height, QImage::Format_Grayscale8);
    if (result.isNull()) return {};
    const double exponent = std::log(0.5) / std::log(s.midtone);
    quint32 black[4]{};
    double range[4]{};
    for (int i = 0; i < 4; ++i) {
        black[i] = f.blackLevel;
        if (f.cfa.size() == 4) black[i] += f.channelBlack[static_cast<unsigned char>(f.cfa.at(i))];
        range[i] = f.whiteLevel - black[i];
    }
    // Lookup by the original 16-bit code instead of evaluating pow() once per
    // sensor pixel. At most 256 KiB, independent of the image dimensions.
    const bool useLookup = quint64(f.width) * f.height >= 65536;
    std::vector<uchar> lookup;
    if (useLookup) {
        lookup.resize(4 * 65536);
        for (int c = 0; c < 4; ++c)
            for (int value = 0; value < 65536; ++value)
                lookup[size_t(c) * 65536 + value] = uchar(transform((double(value) - black[c]) / range[c], s, exponent));
    }
    for (int y = 0; y < f.height; ++y) {
        uchar *out = result.scanLine(y);
        const auto *in = f.pixels.constData() + qsizetype(y) * f.width;
        for (int x = 0; x < f.width; ++x) {
            const int c = ((y & 1) << 1) | (x & 1);
            out[x] = useLookup ? lookup[size_t(c) * 65536 + in[x]]
                               : uchar(transform((double(in[x]) - black[c]) / range[c], s, exponent));
        }
    }
    return result;
}
} // namespace AstroSony
