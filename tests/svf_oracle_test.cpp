#include <catch2/catch_test_macros.hpp>

#include "dsp_test_utils.h"

#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <string>
#include <vector>

// The oracle judges the filter, so it has to be trusted first: each test below checks the
// reference against a value known in closed form, with no filter code involved.

using namespace sdeq::test;

TEST_CASE ("svf oracle: peaking at f0 equals gain")
{
    constexpr double fs = 48000.0, f0 = 1000.0, q = 2.0, tol = 1e-9;
    WorstError worst;

    for (const double gainDb : { -24.0, 12.0 })
    {
        const Biquad b = cookbookDesign (CookbookType::Peaking, fs, f0, q, gainDb);
        worst.add (std::abs (cookbookMagnitudeDb (b, fs, f0) - gainDb), "gain=" + std::to_string (gainDb));
    }

    logCalibration ("svf oracle: peaking at f0 (dB)", worst.value, tol);
    CAPTURE (worst.where, worst.value);
    CHECK (worst.allFinite);
    CHECK (worst.value <= tol);
}

TEST_CASE ("svf oracle: goertzel matches closed form for a short fir")
{
    // h = {1, 0.5, 0.25}: |H(w)|^2 = |1 + 0.5 e^-jw + 0.25 e^-2jw|^2
    const std::vector<double> h { 1.0, 0.5, 0.25 };
    constexpr double tol = 1e-12;
    WorstError worst;

    for (const double w : { 0.0, 0.3, 1.7, 3.0 })
    {
        const std::complex<double> z1 = std::polar (1.0, -w);
        const double expected = std::norm (1.0 + 0.5 * z1 + 0.25 * z1 * z1);
        worst.add (std::abs (goertzelMagSq (h, w) - expected), "w=" + std::to_string (w));
    }

    logCalibration ("svf oracle: goertzel short fir", worst.value, tol);
    CAPTURE (worst.where, worst.value);
    CHECK (worst.allFinite);
    CHECK (worst.value <= tol);
}

TEST_CASE ("svf oracle: sine fit recovers a known amplitude")
{
    constexpr double w = 0.37, amp = 0.8, phase = 1.1, tol = 1e-9;
    std::vector<double> y (5000);
    for (std::size_t n = 0; n < y.size(); ++n)
        y[n] = amp * std::sin (w * static_cast<double> (n) + phase);

    const double err = std::abs (sineAmplitude (y, w, 1000) - amp);

    logCalibration ("svf oracle: sine fit amplitude", err, tol);
    CAPTURE (err);
    CHECK (std::isfinite (err));
    CHECK (err <= tol);
}

TEST_CASE ("svf oracle: shelves are half gain at f0 and full gain on the plateau")
{
    // Half gain at f0 holds for any Q; the plateau checks tell a low shelf from a high
    // shelf (a swapped pair would still pass the f0 check).
    constexpr double fs = 48000.0, f0 = 1000.0;
    constexpr double tolMid = 1e-9, tolPlateau = 0.01;
    WorstError worstMid, worstPlateau;
    int checked = 0;

    for (const double q : { 0.5, 0.7071, 4.0 })
        for (const double gainDb : { -24.0, -6.0, 12.0, 24.0 })
        {
            ++checked;
            const std::string label = "Q=" + std::to_string (q) + " gain=" + std::to_string (gainDb);
            const Biquad low = cookbookDesign (CookbookType::LowShelf, fs, f0, q, gainDb);
            const Biquad high = cookbookDesign (CookbookType::HighShelf, fs, f0, q, gainDb);

            worstMid.add (std::abs (cookbookMagnitudeDb (low, fs, f0) - gainDb / 2.0), "low " + label);
            worstMid.add (std::abs (cookbookMagnitudeDb (high, fs, f0) - gainDb / 2.0), "high " + label);
            worstPlateau.add (std::abs (cookbookMagnitudeDb (low, fs, 1.0) - gainDb), "low " + label);
            worstPlateau.add (std::abs (cookbookMagnitudeDb (high, fs, 0.4999 * fs) - gainDb), "high " + label);
        }

    REQUIRE (checked == 12);

    logCalibration ("svf oracle: shelf at f0 (dB)", worstMid.value, tolMid);
    logCalibration ("svf oracle: shelf plateau (dB)", worstPlateau.value, tolPlateau);

    CAPTURE (worstMid.where, worstMid.value);
    CHECK (worstMid.allFinite);
    CHECK (worstMid.value <= tolMid);

    CAPTURE (worstPlateau.where, worstPlateau.value);
    CHECK (worstPlateau.allFinite);
    CHECK (worstPlateau.value <= tolPlateau);
}

TEST_CASE ("svf oracle: bandpass is 0 dB at f0")
{
    constexpr double fs = 48000.0, tol = 1e-9;
    WorstError worst;
    int checked = 0;
    bool attenuatesAway = true;

    for (const double f0 : { 250.0, 1000.0, 4000.0 })
        for (const double q : { 0.5, 0.7071, 4.0, 18.0 })
        {
            ++checked;
            const Biquad b = cookbookDesign (CookbookType::BandPass0dB, fs, f0, q, 0.0);
            worst.add (std::abs (cookbookMagnitudeDb (b, fs, f0)),
                       "f0=" + std::to_string (f0) + " Q=" + std::to_string (q));

            // A band-pass, not a pass-through: well below 0 dB three octaves away.
            attenuatesAway = attenuatesAway && cookbookMagnitudeDb (b, fs, f0 / 8.0) < -6.0
                             && cookbookMagnitudeDb (b, fs, f0 * 8.0) < -6.0;
        }

    REQUIRE (checked == 12);

    logCalibration ("svf oracle: bandpass at f0 (dB)", worst.value, tol);
    CAPTURE (worst.where, worst.value);
    CHECK (worst.allFinite);
    CHECK (worst.value <= tol);
    CHECK (attenuatesAway);
}

TEST_CASE ("svf oracle: J of a clean sine is about one")
{
    constexpr double fs = 48000.0, f = 100.0;
    const double w = 2.0 * std::numbers::pi * f / fs;
    std::vector<double> y (48000);
    for (std::size_t n = 0; n < y.size(); ++n)
        y[n] = std::sin (w * static_cast<double> (n));

    const double j = smoothnessJ (y, w, 0);
    logCalibration ("svf oracle: J of clean sine (|J-1|)", std::abs (j - 1.0), 1e-3);
    CAPTURE (j);
    CHECK (std::isfinite (j));
    CHECK (j >= 0.999);
    CHECK (j <= 1.001);
}

TEST_CASE ("svf oracle: J metric flags an injected step")
{
    constexpr double fs = 48000.0, f = 100.0;
    const double w = 2.0 * std::numbers::pi * f / fs;
    std::vector<double> y (48000);
    for (std::size_t n = 0; n < y.size(); ++n)
        y[n] = std::sin (w * static_cast<double> (n)) + (n >= 24000 ? 1e-3 : 0.0);

    const double j = smoothnessJ (y, w, 0);
    std::printf ("CALIBRATION svf oracle: J with 1e-3 step injected J=%.4g (flag above 1.1)\n", j);
    CAPTURE (j);
    CHECK (std::isfinite (j));
    CHECK (j > 1.1);

    const std::vector<double> silent (100, 0.0);
    CHECK (std::isnan (smoothnessJ (silent, w, 0)));
}
