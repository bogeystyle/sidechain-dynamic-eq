#include <catch2/catch_test_macros.hpp>

#include "dsp/EqResponse.h"
#include "dsp/Svf.h"
#include "svf_test_helpers.h"

#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <string>
#include <vector>

using namespace sdeq::test;
using sdeq::dsp::EqResponse;
using sdeq::dsp::FilterType;

TEST_CASE ("svf eq response: bell at fc equals gain", "[quick]")
{
    constexpr double fs = 48000.0;
    WorstError worst;

    for (const double g : { -24.0, -9.0, 9.0, 24.0 })
    {
        const sdeq::dsp::SvfCoeffs c = sdeq::dsp::makeCoeffs (FilterType::Bell, fs, 1000.0, 2.0, g);
        worst.add (std::abs (EqResponse::magnitudeDb (c, fs, 1000.0) - g), describe (FilterType::Bell, fs, 1000.0, 2.0, g));
    }

    CAPTURE (worst.where);
    logCalibration ("svf eq response: bell at fc equals gain", worst.value, 1e-9);
    REQUIRE (worst.allFinite);
    CHECK (worst.value <= 1e-9);
}

namespace {
using sdeq::dsp::SvfCoeffs;

bool cookbookDbUsable (FilterType type, double dbExpected)
{
    return type != FilterType::BandPass || dbExpected > -60.0;
}
} // namespace

TEST_CASE ("svf eq response: matches cookbook across the grid", "[slow]")
{
    constexpr double tol = 1e-6; // dB
    WorstError worst;
    int configs = 0;

    for (const double fs : { 44100.0, 48000.0, 96000.0 })
        for (const FilterType type : { FilterType::Bell, FilterType::LowShelf, FilterType::HighShelf, FilterType::BandPass })
            for (const double fc : { 50.0, 250.0, 1000.0, 4000.0, 12000.0, 20000.0 })
                for (const double q : { 0.3, 0.7071, 2.0, 8.0, 18.0 })
                    for (const double gainDb : { -24.0, -9.0, 9.0, 24.0 })
                    {
                        if (type == FilterType::BandPass && gainDb != -24.0)
                            continue; // gain is ignored, assert each BandPass config once
                        ++configs;
                        const std::string label = describe (type, fs, fc, q, gainDb);
                        const SvfCoeffs c = sdeq::dsp::makeCoeffs (type, fs, fc, q, gainDb);
                        const Biquad ref = cookbookDesign (toCookbookType (type), fs, fc, q, gainDb);

                        for (const double f : probeFreqs (fs, fc))
                        {
                            const double expectedDb = cookbookMagnitudeDb (ref, fs, f);
                            if (! cookbookDbUsable (type, expectedDb))
                                continue;
                            worst.add (std::abs (EqResponse::magnitudeDb (c, fs, f) - expectedDb), label);
                        }
                    }

    CAPTURE (worst.where);
    REQUIRE (configs == 1080 + 90);
    logCalibration ("svf eq response: matches cookbook across the grid", worst.value, tol);
    REQUIRE (worst.allFinite);
    CHECK (worst.value <= tol);
}

TEST_CASE ("svf eq response: matches the measured filter", "[slow]")
{
    constexpr double tol = 0.01; // dB, float path
    WorstError worst;
    int configs = 0;

    for (const double fs : { 44100.0, 48000.0, 96000.0 })
        for (const FilterType type : { FilterType::Bell, FilterType::LowShelf, FilterType::HighShelf, FilterType::BandPass })
            for (const double fc : { 50.0, 1000.0, 12000.0 })
                for (const double q : { 0.7071, 8.0 })
                    for (const double gainDb : { -24.0, 24.0 })
                    {
                        ++configs;
                        const std::string label = describe (type, fs, fc, q, gainDb);
                        const SvfCoeffs c = sdeq::dsp::makeCoeffs (type, fs, fc, q, gainDb);
                        const std::size_t n = settleLength (c.g, c.k);
                        CAPTURE (label);
                        REQUIRE (n <= (1u << 21));
                        const std::vector<double> h = impulseResponseFloat (c, n);

                        for (const double f : probeFreqs (fs, fc))
                        {
                            const double curveDb = EqResponse::magnitudeDb (c, fs, f);
                            if (type == FilterType::BandPass && curveDb <= -60.0)
                                continue;
                            const double w = 2.0 * std::numbers::pi * f / fs;
                            worst.add (std::abs (10.0 * std::log10 (goertzelMagSq (h, w)) - curveDb), label);
                        }
                    }

    CAPTURE (worst.where);
    REQUIRE (configs == 144);
    logCalibration ("svf eq response: matches the measured filter", worst.value, tol);
    REQUIRE (worst.allFinite);
    CHECK (worst.value <= tol);
}

TEST_CASE ("svf eq response: closed-form anchors", "[quick]")
{
    constexpr double fs = 48000.0;
    constexpr double fc = 1000.0;
    WorstError tight, nyquist;

    for (const double q : { 0.3, 0.7071, 4.0 })
        for (const double gain : { -24.0, -9.0, 9.0, 24.0 })
        {
            const SvfCoeffs lo = sdeq::dsp::makeCoeffs (FilterType::LowShelf, fs, fc, q, gain);
            const SvfCoeffs hi = sdeq::dsp::makeCoeffs (FilterType::HighShelf, fs, fc, q, gain);
            const std::string lLo = describe (FilterType::LowShelf, fs, fc, q, gain);
            const std::string lHi = describe (FilterType::HighShelf, fs, fc, q, gain);

            tight.add (std::abs (EqResponse::magnitudeDb (lo, fs, fc) - gain / 2.0), lLo + " at fc");
            tight.add (std::abs (EqResponse::magnitudeDb (hi, fs, fc) - gain / 2.0), lHi + " at fc");
            tight.add (std::abs (EqResponse::magnitudeDb (lo, fs, 0.0) - gain), lLo + " at 0 Hz");
            tight.add (std::abs (EqResponse::magnitudeDb (hi, fs, 0.0) - 0.0), lHi + " at 0 Hz");
            nyquist.add (std::abs (EqResponse::magnitudeDb (lo, fs, 0.5 * fs) - 0.0), lLo + " at fs/2");
            nyquist.add (std::abs (EqResponse::magnitudeDb (hi, fs, 0.5 * fs) - gain), lHi + " at fs/2");
        }

    for (const double q : { 0.3, 0.7071, 4.0 })
    {
        const SvfCoeffs bp = sdeq::dsp::makeCoeffs (FilterType::BandPass, fs, fc, q, 0.0);
        tight.add (std::abs (EqResponse::magnitudeDb (bp, fs, fc)), describe (FilterType::BandPass, fs, fc, q, 0.0) + " at fc");
    }

    CAPTURE (tight.where, nyquist.where);
    logCalibration ("svf eq response: closed-form anchors (tight)", tight.value, 1e-9);
    logCalibration ("svf eq response: closed-form anchors (fs/2)", nyquist.value, 1e-6);
    REQUIRE (tight.allFinite);
    REQUIRE (nyquist.allFinite);
    CHECK (tight.value <= 1e-9);
    CHECK (nyquist.value <= 1e-6);
}

TEST_CASE ("svf eq response: UI guards", "[quick]")
{
    constexpr double fs = 48000.0;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    int nonFinite = 0;

    for (const FilterType type : { FilterType::Bell, FilterType::LowShelf, FilterType::HighShelf, FilterType::BandPass })
    {
        const SvfCoeffs c = sdeq::dsp::makeCoeffs (type, fs, 1000.0, 2.0, 12.0);
        for (const double f : { -100.0, 0.0, fs, 10.0 * fs, nan, inf, -inf })
        {
            nonFinite += ! std::isfinite (EqResponse::magnitudeSquared (c, fs, f));
            nonFinite += ! std::isfinite (EqResponse::magnitudeDb (c, fs, f));
        }
        for (const double badFs : { 0.0, -1.0, nan })
        {
            nonFinite += ! std::isfinite (EqResponse::magnitudeSquared (c, badFs, 1000.0));
            nonFinite += ! std::isfinite (EqResponse::magnitudeDb (c, badFs, 1000.0));
        }
    }
    CHECK (nonFinite == 0);

    const SvfCoeffs bp = sdeq::dsp::makeCoeffs (FilterType::BandPass, fs, 1000.0, 2.0, 0.0);
    CHECK (EqResponse::magnitudeDb (bp, fs, 0.0) == -200.0);

    const SvfCoeffs passThrough;
    CHECK (EqResponse::magnitudeDb (passThrough, fs, 1000.0) == 0.0);
}
