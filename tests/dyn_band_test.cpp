#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

#include "dsp/Band.h"
#include "dsp/Svf.h"
#include "dyn_test_utils.h"

namespace {

// Feeds a mono sine key to the band one sample at a time and returns the reduction after
// every sample.
std::vector<double> runKeyTone (sdeq::dsp::Band& band, double fs, double toneHz, double amp, std::size_t numSamples)
{
    std::vector<double> gr;
    gr.reserve (numSamples);

    for (std::size_t n = 0; n < numSamples; ++n)
    {
        const double key = amp * std::sin (2.0 * std::numbers::pi * toneHz * static_cast<double> (n) / fs);
        band.updateGain (&key, 1);
        gr.push_back (band.reductionDb());
    }
    return gr;
}

bool sameCoeffs (const sdeq::dsp::SvfCoeffs& a, const sdeq::dsp::SvfCoeffs& b)
{
    return a.g == b.g && a.k == b.k && a.a1 == b.a1 && a.a2 == b.a2 && a.a3 == b.a3
           && a.m0 == b.m0 && a.m1 == b.m1 && a.m2 == b.m2;
}

} // namespace

TEST_CASE ("dyn band tracer: in-band key tone gives the expected gain reduction")
{
    constexpr double fs = 48000.0;
    constexpr double toneHz = 1000.0;
    constexpr double tolDb = 0.05;
    const double amp = std::pow (10.0, -10.0 / 20.0);

    sdeq::dsp::BandParams p;
    p.enabled = true;
    p.type = sdeq::dsp::FilterType::Bell;
    p.freqHz = 1000.0;
    p.q = 1.0;
    p.gainDb = 0.0;
    p.thresholdDb = -22.0;
    p.ratio = 4.0;
    p.maxCutDb = 24.0;
    p.attackMs = 20.0;
    p.releaseMs = 20.0;
    p.externalKey = false;
    p.detectorFollowsBand = true;

    sdeq::dsp::Band band;
    band.prepare (fs);
    band.setParams (p);

    const std::vector<double> gr = runKeyTone (band, fs, toneHz, amp, 48000);
    REQUIRE (gr.size() == 48000);

    // Last 4800 samples are 100 whole key cycles, so the 2f ripple averages out.
    double sum = 0.0;
    for (std::size_t n = gr.size() - 4800; n < gr.size(); ++n)
        sum += gr[n];
    const double measured = sum / 4800.0;

    const double expected = sdeq::test::expectedGrDb (fs, toneHz, amp, p.freqHz, p.q, p.thresholdDb, p.ratio, p.maxCutDb);
    const double err = std::abs (measured - expected);
    sdeq::test::logCalibration ("dyn band tracer", err, tolDb);

    CAPTURE (measured, expected);
    CHECK (std::isfinite (err));
    CHECK (err <= tolDb);

    // The audio filter must be exactly what a fresh design gives for the same gain.
    sdeq::dsp::SvfDesign fresh;
    fresh.setup (sdeq::dsp::FilterType::Bell, fs, 1000.0, 1.0, 0.0 - band.reductionDb());
    CHECK (sameCoeffs (band.audioCoeffs(), fresh.coeffs()));
}
