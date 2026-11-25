#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <numbers>
#include <vector>

#include "plugin_test_helpers.h"

// Phase tracer: parameters -> APVTS atomics -> toBandParams -> engine on the 16-sample grid ->
// processBlock, run offline. Band 3 is External-keyed at 3 kHz; the key plays for the first
// half second and then stops.

namespace {

using sdeq::test::Planar;

constexpr double kFs = 48000.0;
constexpr int kBlock = 512;
constexpr std::size_t kNumSamples = 48000;  // 1.0 s
constexpr std::size_t kKeyStops = 24000;    // 0.5 s
constexpr int kBand3 = 2;                   // band index 0..3, parameter prefix b3_

struct TracerRun
{
    Planar in;                      // main L, main R, then key L, key R when the key bus is on
    Planar out;                     // the same channels after processBlock
    sdeq::BandParamValues values;   // band 3 as the processor read it
    bool keyBusOn = true;
};

Planar makeInput (bool keyBusOn)
{
    Planar planar (keyBusOn ? 4u : 2u, std::vector<float> (kNumSamples, 0.0f));
    for (std::size_t i = 0; i < kNumSamples; ++i)
    {
        const double phase = 2.0 * std::numbers::pi * 3000.0 * static_cast<double> (i) / kFs;
        const float tone = 0.5f * static_cast<float> (std::sin (phase));
        planar[0][i] = tone;
        planar[1][i] = tone;
        if (keyBusOn && i < kKeyStops)
        {
            planar[2][i] = tone;
            planar[3][i] = tone;
        }
    }
    return planar;
}

TracerRun runTracer (bool keyBusOn)
{
    using namespace sdeq::test;

    PluginFixture fixture;  // first, so it outlives the processor
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(),
               keyBusOn ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled());
    prepareProcessor (proc, kFs, kBlock);

    // Band 3: a 3 kHz bell keyed externally. The other bands stay at their defaults (off).
    setParam (proc, "b3_on", 1.0f);
    setParam (proc, "b3_type", 0.0f);
    setParam (proc, "b3_freq", 3000.0f);
    setParam (proc, "b3_q", 1.5f);
    setParam (proc, "b3_gain", 0.0f);
    setParam (proc, "b3_thresh", -35.0f);
    setParam (proc, "b3_ratio", 4.0f);
    setParam (proc, "b3_maxcut", 9.0f);
    setParam (proc, "b3_attack", 5.0f);
    setParam (proc, "b3_release", 120.0f);
    setParam (proc, "b3_key", 1.0f);

    TracerRun run;
    run.keyBusOn = keyBusOn;
    run.values = readBandValues (proc, kBand3);
    run.in = makeInput (keyBusOn);
    run.out = processInBlocks (proc, run.in, kBlock);
    return run;
}

double rmsDb (const std::vector<float>& x, double fromSec, double toSec)
{
    const auto a = static_cast<std::size_t> (fromSec * kFs);
    const auto b = static_cast<std::size_t> (toSec * kFs);
    double sum = 0.0;
    for (std::size_t i = a; i < b; ++i)
        sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
    return 10.0 * std::log10 (sum / static_cast<double> (b - a));
}

// Output level relative to the input level (left channel) over a time window, in dB.
double levelChangeDb (const TracerRun& run, double fromSec, double toSec)
{
    return rmsDb (run.out[0], fromSec, toSec) - rmsDb (run.in[0], fromSec, toSec);
}

// Runs the same signal through the oracle engine in one process() call and returns how many
// output samples differ bit for bit from the processor's, over both main channels.
std::size_t oracleMismatches (const TracerRun& run)
{
    std::array<sdeq::dsp::BandParams, 4> bands {};
    bands[static_cast<std::size_t> (kBand3)] = sdeq::toBandParams (run.values);
    auto oracle = sdeq::test::makeOracleEngine (kFs, bands);

    Planar main { run.in[0], run.in[1] };
    std::array<float*, 2> mainPtrs { main[0].data(), main[1].data() };
    std::array<const float*, 2> keyPtrs {};
    if (run.keyBusOn)
        keyPtrs = { run.in[2].data(), run.in[3].data() };

    oracle.process (mainPtrs.data(), 2, run.keyBusOn ? keyPtrs.data() : nullptr, run.keyBusOn ? 2 : 0,
                    static_cast<int> (kNumSamples));

    std::size_t mismatches = 0;
    for (std::size_t c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < kNumSamples; ++i)
            if (std::memcmp (&main[c][i], &run.out[c][i], sizeof (float)) != 0)
                ++mismatches;
    return mismatches;
}

} // namespace

TEST_CASE ("plugin_tracer: external-keyed band ducks only while the key plays", "[plugin_tracer]")
{
    const auto run = runTracer (true);
    const double whileKeyDb = levelChangeDb (run, 0.4, 0.5);
    const double afterKeyDb = levelChangeDb (run, 0.9, 1.0);
    CAPTURE (whileKeyDb, afterKeyDb);

    CHECK (whileKeyDb >= -10.0);
    CHECK (whileKeyDb <= -7.0);
    CHECK (std::abs (afterKeyDb) <= 0.5);
}

TEST_CASE ("plugin_tracer: processor output is bit-identical to the oracle engine", "[plugin_tracer]")
{
    const auto run = runTracer (true);
    CHECK (oracleMismatches (run) == 0);
}

TEST_CASE ("plugin_tracer: every output sample is finite", "[plugin_tracer]")
{
    const auto run = runTracer (true);
    std::size_t nonFinite = 0;
    for (const auto& channel : run.out)
        for (const float s : channel)
            if (! std::isfinite (s))
                ++nonFinite;
    CHECK (nonFinite == 0);
}

TEST_CASE ("plugin_tracer: a disabled key bus makes an external band key from the main signal (D1)",
           "[plugin_tracer]")
{
    const auto run = runTracer (false);
    const double earlyDb = levelChangeDb (run, 0.4, 0.5);
    const double lateDb = levelChangeDb (run, 0.9, 1.0);
    CAPTURE (earlyDb, lateDb);

    // The main tone never stops, so a main-keyed band keeps cutting for the whole second.
    CHECK (earlyDb >= -10.0);
    CHECK (earlyDb <= -7.0);
    CHECK (lateDb >= -10.0);
    CHECK (lateDb <= -7.0);
    CHECK (oracleMismatches (run) == 0);
}
