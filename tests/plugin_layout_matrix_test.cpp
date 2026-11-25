// QUAL-02: every layout a host can negotiate gives finite output that equals the engine driven
// directly, and unused buffer channels never leak.

#include "plugin_test_helpers.h"

#include <cmath>
#include <cstring>
#include <numbers>

namespace {

using namespace sdeq::test;
namespace ids = sdeq::params;

constexpr double kFs = 48000.0;
constexpr int kN = 24000;

// Deterministic broadband noise in [-0.5, 0.5].
Planar makeNoise (int channels, int n, unsigned seed)
{
    Planar p (static_cast<std::size_t> (channels), std::vector<float> (static_cast<std::size_t> (n)));
    unsigned s = seed;
    for (auto& ch : p)
        for (auto& v : ch)
        {
            s = s * 1664525u + 1013904223u;
            v = (static_cast<float> (s >> 8) / 16777216.0f - 0.5f);
        }
    return p;
}

Planar makeBurst (int channels, int n)
{
    Planar p (static_cast<std::size_t> (channels), std::vector<float> (static_cast<std::size_t> (n), 0.0f));
    for (auto& ch : p)
        for (int i = 0; i < n / 2; ++i)
            ch[static_cast<std::size_t> (i)] = 0.4f * static_cast<float> (std::sin (2.0 * std::numbers::pi * 3000.0 * i / kFs));
    return p;
}

void configure (SidechainEQAudioProcessor& proc)
{
    for (int b = 0; b < 4; ++b)
    {
        setParam (proc, ids::bandParamId (b, ids::kOn), 1.0f);
        setParam (proc, ids::bandParamId (b, ids::kFreq), 300.0f * static_cast<float> (b + 1) * static_cast<float> (b + 1));
        setParam (proc, ids::bandParamId (b, ids::kGain), b % 2 == 0 ? -3.0f : 2.0f);
        setParam (proc, ids::bandParamId (b, ids::kThresh), -40.0f);
        setParam (proc, ids::bandParamId (b, ids::kMaxCut), 8.0f);
    }
    setParam (proc, ids::bandParamId (3, ids::kKey), 1.0f); // External
}

// extraNaN channels are appended after the active buses.
void runLayout (int mainCh, int keyCh, int extraNaN)
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    const auto set = [] (int n) { return n == 0 ? juce::AudioChannelSet::disabled()
                                  : n == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo(); };
    setLayout (proc, set (mainCh), set (keyCh));
    prepareProcessor (proc, kFs, 480);
    configure (proc);

    Planar in = makeNoise (mainCh, kN, 7u);
    const Planar key = makeBurst (keyCh, kN);
    for (const auto& k : key)
        in.push_back (k);
    for (int e = 0; e < extraNaN; ++e)
        in.emplace_back (static_cast<std::size_t> (kN), std::nanf (""));

    std::array<sdeq::dsp::BandParams, 4> bands;
    for (int b = 0; b < 4; ++b)
        bands[static_cast<std::size_t> (b)] = sdeq::toBandParams (readBandValues (proc, b));
    auto engine = makeOracleEngine (kFs, bands);

    Planar expected (in.begin(), in.begin() + mainCh);
    for (int pos = 0; pos < kN; pos += 480)
    {
        std::array<float*, 2> m {};
        std::array<const float*, 2> k {};
        for (int c = 0; c < mainCh; ++c)
            m[static_cast<std::size_t> (c)] = expected[static_cast<std::size_t> (c)].data() + pos;
        for (int c = 0; c < keyCh; ++c)
            k[static_cast<std::size_t> (c)] = in[static_cast<std::size_t> (mainCh + c)].data() + pos;
        engine.process (m.data(), mainCh, keyCh > 0 ? k.data() : nullptr, keyCh, 480);
    }

    const auto got = processInBlocks (proc, in, 480);
    for (int c = 0; c < mainCh; ++c)
    {
        for (const float v : got[static_cast<std::size_t> (c)])
            REQUIRE (std::isfinite (v));
        REQUIRE (std::memcmp (got[static_cast<std::size_t> (c)].data(), expected[static_cast<std::size_t> (c)].data(),
                              static_cast<std::size_t> (kN) * sizeof (float)) == 0);
    }
}

} // namespace

TEST_CASE ("plugin_layout_matrix: stereo main + stereo key") { runLayout (2, 2, 0); }
TEST_CASE ("plugin_layout_matrix: stereo main + disabled key") { runLayout (2, 0, 0); }
TEST_CASE ("plugin_layout_matrix: mono main + mono key") { runLayout (1, 1, 0); }
TEST_CASE ("plugin_layout_matrix: mono main + disabled key") { runLayout (1, 0, 0); }
TEST_CASE ("plugin_layout_matrix: mono main + stereo key") { runLayout (1, 2, 0); }
TEST_CASE ("plugin_layout_matrix: NaN in channels beyond the active buses never reaches the output")
{
    runLayout (1, 0, 2);
    runLayout (2, 0, 2);
    runLayout (1, 1, 1);
}
