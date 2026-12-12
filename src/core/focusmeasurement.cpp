#include "focusmeasurement.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace AstroSony {
namespace {
double median(std::vector<double> values)
{
    const auto middle = values.begin() + values.size() / 2;
    std::nth_element(values.begin(), middle, values.end());
    const double upper = *middle;
    if (values.size() % 2) return upper;
    return (upper + *std::max_element(values.begin(), middle)) / 2.0;
}

FocusMeasurement invalid(const char *reason)
{
    FocusMeasurement result;
    result.reason = QString::fromLatin1(reason);
    return result;
}
} // namespace

FocusMeasurement measureFocus(std::span<const float> pixels, int width, int height,
                              double selectedX, double selectedY,
                              int apertureRadius, float saturation)
{
    if (width <= 0 || height <= 0 || apertureRadius < 4 || apertureRadius > 128 ||
        !std::isfinite(selectedX) || !std::isfinite(selectedY) ||
        !std::isfinite(saturation) || saturation <= 0 ||
        static_cast<size_t>(width) > std::numeric_limits<size_t>::max() / static_cast<size_t>(height) ||
        pixels.size() != static_cast<size_t>(width) * static_cast<size_t>(height))
        return invalid("Invalid image, aperture, or saturation level");

    const double outer = apertureRadius * 1.75;
    if (selectedX - outer < 0 || selectedY - outer < 0 ||
        selectedX + outer > width - 1 || selectedY + outer > height - 1)
        return invalid("Star is too close to the image boundary");

    const int left = static_cast<int>(std::floor(selectedX - outer));
    const int right = static_cast<int>(std::ceil(selectedX + outer));
    const int top = static_cast<int>(std::floor(selectedY - outer));
    const int bottom = static_cast<int>(std::ceil(selectedY + outer));
    std::vector<double> backgroundSamples;
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            const double r = std::hypot(x - selectedX, y - selectedY);
            if (r < apertureRadius * 1.25 || r > outer) continue;
            const float value = pixels[static_cast<size_t>(y) * width + x];
            if (!std::isfinite(value) || value >= saturation)
                return invalid("Background contains invalid or saturated pixels");
            backgroundSamples.push_back(value);
        }
    }
    if (backgroundSamples.size() < 20) return invalid("Insufficient background samples");
    const double background = median(backgroundSamples);
    for (double &value : backgroundSamples) value = std::abs(value - background);
    const double noise = 1.4826 * median(backgroundSamples);

    double peak = 0, weight = 0, cx = 0, cy = 0;
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            if (std::hypot(x - selectedX, y - selectedY) > apertureRadius) continue;
            const float raw = pixels[static_cast<size_t>(y) * width + x];
            if (!std::isfinite(raw)) return invalid("Star contains invalid pixels");
            if (raw >= saturation) return invalid("Star is saturated");
            const double signal = std::max(0.0, raw - background);
            peak = std::max(peak, signal);
            weight += signal;
            cx += x * signal;
            cy += y * signal;
        }
    }
    if (weight <= 0 || peak <= 0 || peak < 5 * noise)
        return invalid("Insufficient star signal above background noise");
    cx /= weight;
    cy /= weight;
    if (std::hypot(cx - selectedX, cy - selectedY) > apertureRadius * 0.5)
        return invalid("Star centroid is outside the selected area");

    struct Sample { double radius; double flux; };
    std::vector<Sample> samples;
    std::vector<double> profileSum(apertureRadius + 1, 0.0);
    std::vector<int> profileCount(apertureRadius + 1, 0);
    double total = 0;
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            const double radius = std::hypot(x - cx, y - cy);
            if (radius >= apertureRadius) continue;
            const float raw = pixels[static_cast<size_t>(y) * width + x];
            if (!std::isfinite(raw) || raw >= saturation)
                return invalid("Star contains invalid or saturated pixels");
            const double flux = raw - background;
            samples.push_back({radius, flux});
            total += flux;
            const int bin = static_cast<int>(radius);
            profileSum[bin] += flux;
            ++profileCount[bin];
        }
    }
    if (total <= 5 * noise * std::sqrt(static_cast<double>(samples.size())))
        return invalid("Insufficient integrated star signal");
    std::sort(samples.begin(), samples.end(), [](const Sample &a, const Sample &b) { return a.radius < b.radius; });
    double cumulative = 0, hfr = -1;
    for (const auto &sample : samples) {
        cumulative += sample.flux;
        if (cumulative >= total / 2) { hfr = sample.radius; break; }
    }
    if (hfr < 0 || profileCount[0] == 0) return invalid("Unable to measure the star profile");

    // Annular averages reduce the influence of individual noisy pixels. The
    // first and each subsequent bin represent a one-pixel radial interval.
    const double halfPeak = profileSum[0] / profileCount[0] / 2;
    if (halfPeak <= 0) return invalid("Unable to measure the star peak");
    double fwhm = -1;
    double previous = profileSum[0] / profileCount[0];
    for (int i = 1; i < apertureRadius; ++i) {
        if (!profileCount[i]) continue;
        const double current = profileSum[i] / profileCount[i];
        if (current <= halfPeak && previous > halfPeak) {
            const double fraction = (previous - halfPeak) / (previous - current);
            fwhm = 2 * (i - 0.5 + fraction);
            break;
        }
        previous = current;
    }
    if (fwhm <= 0) return invalid("Star profile does not reach half maximum inside the aperture");
    // A single hot pixel can otherwise look like a sharply focused star. A
    // profile whose half-flux radius is below half a sample has not been
    // spatially resolved, so neither radius nor width is reliable.
    if (hfr < 0.5 || fwhm < 2.0)
        return invalid("Star is under-resolved or may be a hot pixel");
    FocusMeasurement result;
    result.valid = true;
    result.hfr = hfr;
    result.fwhm = fwhm;
    result.centroidX = cx;
    result.centroidY = cy;
    result.background = background;
    result.backgroundNoise = noise;
    return result;
}
} // namespace AstroSony
