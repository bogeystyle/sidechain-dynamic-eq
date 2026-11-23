#pragma once

// Analytic magnitude response of one SVF band, for the UI curve. Reads only SvfCoeffs, the
// same struct tick() runs with, so the drawn curve cannot drift from the audio path (D-02).
// Closed form with x = tan(pi f / fs) / g, one tan per call:
//   Nr = m0 (1 - x^2) + m2,  Ni = x (m0 k + m1),  Dr = 1 - x^2,  Di = k x
// Safe for UI use: f clamps to [0, fs/2], non-finite input or fs <= 0 gives 0 dB, output
// floors at -200 dB.

#include "dsp/Svf.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace sdeq::dsp {

struct EqResponse
{
    static double magnitudeSquared (const SvfCoeffs& c, double sampleRate, double freqHz) noexcept
    {
        if (! std::isfinite (freqHz) || ! std::isfinite (sampleRate) || sampleRate <= 0.0)
            return 1.0;

        if (c.g == 0.0)
        {
            const double pass = c.m0 + c.m2;
            return pass * pass;
        }

        const double f = std::clamp (freqHz, 0.0, 0.5 * sampleRate);
        const double x = std::tan (std::numbers::pi * f / sampleRate) / c.g;
        const double x2 = x * x;
        const double nr = c.m0 * (1.0 - x2) + c.m2;
        const double ni = x * (c.m0 * c.k + c.m1);
        const double dr = 1.0 - x2;
        const double di = c.k * x;
        return (nr * nr + ni * ni) / (dr * dr + di * di);
    }

    static double magnitudeDb (const SvfCoeffs& c, double sampleRate, double freqHz) noexcept
    {
        // std::max (NaN, floor) returns NaN, so a non-finite magnitude (NaN coefficients) is
        // mapped to the documented 0 dB before the floor is applied.
        const double m = magnitudeSquared (c, sampleRate, freqHz);
        if (! std::isfinite (m))
            return 0.0;
        return 10.0 * std::log10 (std::max (m, 1e-20));
    }
};

} // namespace sdeq::dsp
