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

namespace {

// Per-sample levels of a stereo key given as two channel vectors, on a fresh detector.
std::vector<double> stereoLevels (const std::vector<double>& l, const std::vector<double>& r, double fs)
{
    sdeq::dsp::LevelDetector det;
    det.prepare (fs, 1000.0, 1.0, sdeq::dsp::DetectorTuning {});
    std::vector<double> out;
    out.reserve (l.size());
    for (std::size_t n = 0; n < l.size(); ++n)
    {
        const double frame[2] = { l[n], r[n] };
        out.push_back (det.step (frame, 2));
    }
    return out;
}

} // namespace

TEST_CASE ("dyn detector: stereo link is symmetric")
{
    constexpr double fs = 48000.0;
    auto a = sdeq::test::whiteNoise (48000, 11);
    auto b = sdeq::test::whiteNoise (48000, 12);
    for (auto& v : a) v *= 0.3;
    for (auto& v : b) v *= 0.3;
    const std::vector<double> zero (a.size(), 0.0);
    std::vector<double> negA (a.size());
    for (std::size_t i = 0; i < a.size(); ++i) negA[i] = -a[i];

    // (1) mono {a} vs stereo {a, a}
    sdeq::dsp::LevelDetector mono;
    mono.prepare (fs, 1000.0, 1.0, sdeq::dsp::DetectorTuning {});
    std::vector<double> monoLv;
    for (std::size_t n = 0; n < a.size(); ++n)
        monoLv.push_back (mono.step (&a[n], 1));
    CHECK (monoLv == stereoLevels (a, a, fs));
    // (2) L-only vs R-only
    CHECK (stereoLevels (a, zero, fs) == stereoLevels (zero, a, fs));
    // (3) anti-phase
    CHECK (stereoLevels (a, negA, fs) == stereoLevels (a, a, fs));
    // (4) swapped channels
    CHECK (stereoLevels (a, b, fs) == stereoLevels (b, a, fs));

    // (5) centered tone is 10*log10(2) above the same tone in one channel only
    const auto t = sdeq::test::toneWithFade (1000.0, std::pow (10.0, -10.0 / 20.0), fs, 48000, 0);
    const std::size_t w = sdeq::test::wholePeriodWindow (fs, 1000.0, 0.5);
    auto meanLevel = [&] (const std::vector<double>& l, const std::vector<double>& r)
    {
        sdeq::dsp::LevelDetector det;
        det.prepare (fs, 1000.0, 1.0, sdeq::dsp::DetectorTuning {});
        double sum = 0.0;
        for (std::size_t n = 0; n < l.size(); ++n)
        {
            const double frame[2] = { l[n], r[n] };
            det.step (frame, 2);
            if (n >= l.size() - w)
                sum += det.meanSquare();
        }
        return 10.0 * std::log10 (2.0 * sum / static_cast<double> (w));
    };
    const std::vector<double> z (t.size(), 0.0);
    const double diff = meanLevel (t, t) - meanLevel (t, z);
    const double err = std::abs (diff - 10.0 * std::log10 (2.0));
    sdeq::test::logCalibration ("dyn detector stereo link", err, 0.01);
    CHECK (err <= 0.01);
}

TEST_CASE ("dyn detector: non-finite key and silence decay to the floor")
{
    constexpr double fs = 48000.0;
    sdeq::dsp::LevelDetector det;
    det.prepare (fs, 1000.0, 1.0, sdeq::dsp::DetectorTuning {});
    bool finite = true;
    auto feed = [&] (double l, double r)
    {
        const double frame[2] = { l, r };
        finite = finite && std::isfinite (det.step (frame, 2)) && std::isfinite (det.levelDb());
    };
    auto tone = [&] (std::size_t n)
    {
        for (std::size_t i = 0; i < n; ++i)
        {
            const double v = 0.5 * std::sin (2.0 * std::numbers::pi * 1000.0 * static_cast<double> (i) / fs);
            feed (v, v);
        }
    };
    const double bad[3] = { std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(),
                            -std::numeric_limits<double>::infinity() };

    tone (24000);
    for (int i = 0; i < 100; ++i)
        feed (bad[i % 3], bad[i % 3]);
    tone (4800);
    for (int i = 0; i < (1 << 20); ++i)
        feed (0.0, 0.0);

    CHECK (finite);
    CHECK (det.meanSquare() == 0.0);
    CHECK (det.levelDb() == sdeq::dsp::kLevelFloorDb);
    CHECK (det.bandOutput (0) == 0.0);
    CHECK (det.bandOutput (1) == 0.0);
}

TEST_CASE ("dyn detector: absent key reads the floor")
{
    constexpr double fs = 48000.0;
    const double frame[5] = { 0.3, -0.2, 0.9, 0.9, 0.9 };

    sdeq::dsp::LevelDetector det;
    det.prepare (fs, 1000.0, 1.0, sdeq::dsp::DetectorTuning {});
    CHECK (det.step (nullptr, 2) == -120.0);
    CHECK (det.step (frame, 0) == -120.0);
    CHECK (det.step (frame, -1) == -120.0);

    sdeq::dsp::LevelDetector a, b;
    a.prepare (fs, 1000.0, 1.0, sdeq::dsp::DetectorTuning {});
    b.prepare (fs, 1000.0, 1.0, sdeq::dsp::DetectorTuning {});
    CHECK (a.step (frame, 5) == b.step (frame, 2));

    for (int i = 0; i < 4800; ++i)
    {
        const double v = 0.5 * std::sin (2.0 * std::numbers::pi * 1000.0 * i / fs);
        det.step (&v, 1);
    }
    CHECK (det.meanSquare() > 0.0);
    for (int i = 0; i < (1 << 20); ++i)
        det.step (nullptr, 0);
    CHECK (det.meanSquare() == 0.0);
}
