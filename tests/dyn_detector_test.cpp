#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <numbers>
#include <vector>

#include "dsp/LevelDetector.h"
#include "dyn_test_utils.h"

namespace {

// Runs a mono key through a fresh detector for the whole signal and returns the level in dB
// from the mean of meanSquare() over the last windowSamples samples.
double measureLevelDb (const std::vector<double>& key, double fs, double detHz, double q, std::size_t windowSamples)
{
    sdeq::dsp::LevelDetector det;
    det.prepare (fs, detHz, q, sdeq::dsp::DetectorTuning {});

    double sum = 0.0, powSum = 0.0;
    for (std::size_t n = 0; n < key.size(); ++n)
    {
        det.step (&key[n], 1);
        if (n >= key.size() - windowSamples)
        {
            sum += det.meanSquare();
            powSum += std::pow (10.0, det.levelDb() / 10.0);
        }
    }
    const double w = static_cast<double> (windowSamples);
    const double fromMs = 10.0 * std::log10 (2.0 * sum / w);
    // levelDb() must carry the same factor 2 (sine peak reference) as the ms-based reading.
    const double fromLevel = 10.0 * std::log10 (powSum / w);
    if (std::abs (fromLevel - fromMs) > 1e-9)
        return std::numeric_limits<double>::quiet_NaN();
    return fromMs;
}

} // namespace

TEST_CASE ("dyn detector: tone at the detector frequency reads its amplitude")
{
    const double amp = std::pow (10.0, -10.0 / 20.0);
    constexpr double tolDb = 0.05;
    sdeq::test::WorstError worst;
    int runs = 0;

    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (double f : { 100.0, 1000.0, 4000.0 })
        {
            const auto key = sdeq::test::toneWithFade (f, amp, fs, static_cast<std::size_t> (fs), 0);
            const double level = measureLevelDb (key, fs, f, 1.0, sdeq::test::wholePeriodWindow (fs, f, 0.5));
            worst.add (std::abs (level + 10.0), "fs " + std::to_string (fs) + " f " + std::to_string (f));
            ++runs;
        }

    REQUIRE (runs == 9);
    sdeq::test::logCalibration ("dyn detector tone level", worst.value, tolDb);
    CAPTURE (worst.where);
    CHECK (worst.allFinite);
    CHECK (worst.value <= tolDb);
}

TEST_CASE ("dyn detector: response follows the band-pass oracle")
{
    constexpr double fs = 48000.0;
    constexpr double tolDb = 0.15;
    sdeq::test::WorstError worst;
    int runs = 0, asserted = 0;

    for (double q : { 0.7, 1.0, 4.0 })
    {
        const auto bp = sdeq::test::cookbookDesign (sdeq::test::CookbookType::BandPass0dB, fs, 1000.0, q, 0.0);
        for (double f : sdeq::test::logSpacedFreqs (20.0, 20000.0, 31))
        {
            const auto key = sdeq::test::toneWithFade (f, 1.0, fs, static_cast<std::size_t> (fs), 0);
            const double level = measureLevelDb (key, fs, 1000.0, q, sdeq::test::wholePeriodWindow (fs, f, 0.5));
            const double expected = sdeq::test::cookbookMagnitudeDb (bp, fs, f);
            ++runs;
            if (expected > -60.0)
            {
                worst.add (std::abs (level - expected), "q " + std::to_string (q) + " f " + std::to_string (f));
                ++asserted;
            }
        }
    }

    REQUIRE (runs == 93);
    std::printf ("asserted points: %d\n", asserted);
    REQUIRE (asserted > 40);
    sdeq::test::logCalibration ("dyn detector bandpass response", worst.value, tolDb);
    CAPTURE (worst.where);
    CHECK (worst.allFinite);
    CHECK (worst.value <= tolDb);
}
