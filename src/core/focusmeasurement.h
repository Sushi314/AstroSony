#pragma once

#include <QString>
#include <span>

namespace AstroSony {

// Samples are linear, monochrome values in row-major order. For Bayer data,
// callers must first create an appropriately sampled monochrome plane and
// express coordinates and output units in that plane's pixels. The caller
// must provide the saturation value for the samples, in the same units.
struct FocusMeasurement {
    bool valid = false;
    QString reason;
    double hfr = 0.0;
    double fwhm = 0.0;
    double centroidX = 0.0;
    double centroidY = 0.0;
    double background = 0.0;
    double backgroundNoise = 0.0;
};

// Measures a selected, isolated star within apertureRadius pixels. A complete
// background annulus (1.25 to 1.75 times the aperture radius) is required.
// HFR is the radius containing half the background-subtracted aperture flux;
// FWHM is the diameter at half the peak of the azimuthally averaged profile.
// No display stretch, white balance, gamma or mutation is applied.
FocusMeasurement measureFocus(std::span<const float> pixels, int width, int height,
                              double selectedX, double selectedY,
                              int apertureRadius, float saturation);

} // namespace AstroSony
