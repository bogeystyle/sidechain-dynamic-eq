// Plugin-level smoothing: click bound on a parameter jump, block-size invariance of the whole
// processor, and the settled-equals-engine oracle.

#include "plugin_test_helpers.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

using namespace sdeq::test;
namespace ids = sdeq::params;

constexpr double kFs = 48000.0;

Planar makeTone (int channels, int n, float amp, double hz)
{
    Planar p (static_cast<std::size_t> (channels), std::vector<float> (static_cast<std::size_t> (n)));
    for (int i = 0; i < n; ++i)
        for (auto& ch : p)
            ch[static_cast<std::size_t> (i)] = amp * static_cast<float> (std::sin (2.0 * 3.14159265358979323846 * hz * i / kFs));
    return p;
}

Planar slice (const Planar& p, int from, int to)
{
    Planar r;
    for (const auto& ch : p)
        r.emplace_back (ch.begin() + from, ch.begin() + to);
    return r;
}

float maxStep (const std::vector<float>& x, int from, int to)
{
    float m = 0.0f;
    for (int i = std::max (from, 1); i < to; ++i)
        m = std::max (m, std::abs (x[static_cast<std::size_t> (i)] - x[static_cast<std::size_t> (i - 1)]));
    return m;
}

} // namespace

TEST_CASE ("plugin_smoothing: a band gain jump of -24 dB produces no click")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled());
    prepareProcessor (proc, kFs, 480);
    setParam (proc, ids::bandParamId (0, ids::kOn), 1.0f);
    setParam (proc, ids::bandParamId (0, ids::kType), 0.0f);
    setParam (proc, ids::bandParamId (0, ids::kFreq), 1000.0f);
    setParam (proc, ids::bandParamId (0, ids::kGain), 0.0f);

    constexpr int jump = 24000;
    const auto in = makeTone (2, 48000, 0.5f, 1000.0);
    auto out = processInBlocks (proc, slice (in, 0, jump), 480);
    setParam (proc, ids::bandParamId (0, ids::kGain), -24.0f);
    const auto out2 = processInBlocks (proc, slice (in, jump, 48000), 480);
    for (std::size_t c = 0; c < out.size(); ++c)
        out[c].insert (out[c].end(), out2[c].begin(), out2[c].end());

    const float before = maxStep (out[0], jump / 2, jump);
    const float after = maxStep (out[0], jump, jump + 2400);
    const double tickCoeff = 1.0 - std::exp (-16.0 / (kFs * 0.020));
    const double onePoleStep = 0.5 * (1.0 - std::pow (10.0, -24.0 / 20.0)) * tickCoeff;
    const double bound = 1.1 * before + onePoleStep;
    std::printf ("plugin_smoothing click: before=%.6f after=%.6f bound=%.6f\n", before, after, bound);
    REQUIRE (before > 0.0f);
    REQUIRE (after <= bound);
    // The jump really happened: the tone ends much quieter.
    REQUIRE (maxStep (out[0], 40000, 48000) < 0.5f * before);
}

TEST_CASE ("plugin_smoothing: output is bit-identical for host block sizes 1 to 4096")
{
    PluginFixture fx;
    constexpr int total = 96000;
    constexpr int change = 30000;
    auto in = makeTone (2, total, 0.4f, 1000.0);
    for (int i = 0; i < total; ++i)  // add a second component so the detector moves
        in[1][static_cast<std::size_t> (i)] += 0.2f * static_cast<float> (std::sin (2.0 * 3.14159265358979323846 * 130.0 * i / kFs));

    const auto run = [&] (int blockSize)
    {
        SidechainEQAudioProcessor proc;
        setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled());
        prepareProcessor (proc, kFs, 4096);
        setParam (proc, ids::bandParamId (0, ids::kOn), 1.0f);
        setParam (proc, ids::bandParamId (0, ids::kGain), -6.0f);
        setParam (proc, ids::bandParamId (1, ids::kOn), 1.0f);
        setParam (proc, ids::bandParamId (1, ids::kFreq), 130.0f);
        setParam (proc, ids::bandParamId (1, ids::kGain), 4.0f);
        auto out = processInBlocks (proc, slice (in, 0, change), blockSize);
        setParam (proc, ids::bandParamId (0, ids::kGain), -9.0f);
        setParam (proc, ids::bandParamId (0, ids::kFreq), 2000.0f);
        setParam (proc, ids::toJuceString (ids::kOutputGain), 3.0f);
        const auto tail = processInBlocks (proc, slice (in, change, total), blockSize);
        for (std::size_t c = 0; c < out.size(); ++c)
            out[c].insert (out[c].end(), tail[c].begin(), tail[c].end());
        return out;
    };

    const auto reference = run (480);
    for (const int block : { 1, 7, 16, 64, 4096 })
    {
        const auto got = run (block);
        for (std::size_t c = 0; c < got.size(); ++c)
            REQUIRE (std::memcmp (got[c].data(), reference[c].data(), got[c].size() * sizeof (float)) == 0);
    }
}

TEST_CASE ("plugin_smoothing: settled processor output equals the engine bit for bit")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled());
    prepareProcessor (proc, kFs, 480);

    // Set after prepareToPlay, before the first block: applies instantly (the first-block rule).
    setParam (proc, ids::bandParamId (0, ids::kOn), 1.0f);
    setParam (proc, ids::bandParamId (0, ids::kFreq), 800.0f);
    setParam (proc, ids::bandParamId (0, ids::kGain), -8.0f);
    setParam (proc, ids::bandParamId (2, ids::kOn), 1.0f);
    setParam (proc, ids::bandParamId (2, ids::kType), 2.0f);
    setParam (proc, ids::bandParamId (2, ids::kFreq), 6000.0f);
    setParam (proc, ids::bandParamId (2, ids::kGain), 5.0f);

    std::array<sdeq::dsp::BandParams, 4> bands;
    for (int b = 0; b < 4; ++b)
        bands[static_cast<std::size_t> (b)] = sdeq::toBandParams (readBandValues (proc, b));
    auto engine = makeOracleEngine (kFs, bands);

    const int n = 48000;
    auto in = makeTone (2, n, 0.5f, 700.0);
    auto expected = in;
    for (int pos = 0; pos < n; pos += 480)
    {
        std::array<float*, 2> ptrs { expected[0].data() + pos, expected[1].data() + pos };
        engine.process (ptrs.data(), 2, nullptr, 0, 480);
    }
    const auto got = processInBlocks (proc, in, 480);
    for (std::size_t c = 0; c < 2; ++c)
        REQUIRE (std::memcmp (got[c].data(), expected[c].data(), static_cast<std::size_t> (n) * sizeof (float)) == 0);
}

TEST_CASE ("plugin_smoothing: switching a band off and on during playback fades over 5 ms")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled());
    prepareProcessor (proc, kFs, 480);
    setParam (proc, ids::bandParamId (0, ids::kOn), 1.0f);
    setParam (proc, ids::bandParamId (0, ids::kFreq), 1000.0f);
    setParam (proc, ids::bandParamId (0, ids::kGain), -12.0f);
    setParam (proc, ids::bandParamId (0, ids::kMaxCut), 0.0f);

    // Cosine: the switch lands on a peak, where a hard switch is worst.
    constexpr int off = 24000, n = 48000;
    Planar in (2, std::vector<float> (n));
    for (auto& ch : in)
        for (int i = 0; i < n; ++i)
            ch[static_cast<std::size_t> (i)] = 0.9f * static_cast<float> (std::cos (2.0 * 3.14159265358979323846 * 1000.0 * i / kFs));
    auto out = processInBlocks (proc, slice (in, 0, off), 480);
    setParam (proc, ids::bandParamId (0, ids::kOn), 0.0f);
    const auto out2 = processInBlocks (proc, slice (in, off, n), 480);
    for (std::size_t c = 0; c < 2; ++c)
        out[c].insert (out[c].end(), out2[c].begin(), out2[c].end());

    const double ramp = 0.9 * (1.0 - std::pow (10.0, -12.0 / 20.0)) / (0.005 * kFs);
    const double bound = 1.2 * maxStep (in[0], 0, n) + ramp;
    const float step = maxStep (out[0], off, off + 480);
    std::printf ("plugin_smoothing band off click: step=%.6f bound=%.6f\n", step, bound);
    REQUIRE (step <= bound);
    // Fully off after the fade: exactly the input.
    for (int i = off + 16 + 240 + 1; i < n; ++i)
        REQUIRE (out[0][static_cast<std::size_t> (i)] == in[0][static_cast<std::size_t> (i)]);
}
