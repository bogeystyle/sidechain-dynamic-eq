// DYN-05: an External band with no usable key never produces garbage. A silent key (bus enabled,
// zeros) means no reduction; a disabled bus falls back to self-keying (D1/D2).

#include "plugin_test_helpers.h"

#include <cmath>
#include <cstring>
#include <numbers>

namespace {

using namespace sdeq::test;
namespace ids = sdeq::params;

constexpr double kFs = 48000.0;
constexpr int kN = 48000;

Planar makeLoud (int channels, double hz, float amp)
{
    Planar p (static_cast<std::size_t> (channels), std::vector<float> (static_cast<std::size_t> (kN)));
    for (auto& ch : p)
        for (int i = 0; i < kN; ++i)
            ch[static_cast<std::size_t> (i)] = amp * static_cast<float> (std::cos (2.0 * std::numbers::pi * hz * i / kFs));
    return p;
}

void configure (SidechainEQAudioProcessor& proc, bool external, float maxCutDb)
{
    setParam (proc, ids::bandParamId (3, ids::kOn), 1.0f);
    setParam (proc, ids::bandParamId (3, ids::kFreq), 3000.0f);
    setParam (proc, ids::bandParamId (3, ids::kGain), 0.0f);
    setParam (proc, ids::bandParamId (3, ids::kThresh), -35.0f);
    setParam (proc, ids::bandParamId (3, ids::kRatio), 4.0f);
    setParam (proc, ids::bandParamId (3, ids::kMaxCut), maxCutDb);
    setParam (proc, ids::bandParamId (3, ids::kAttack), 5.0f);
    setParam (proc, ids::bandParamId (3, ids::kRelease), 120.0f);
    setParam (proc, ids::bandParamId (3, ids::kKey), external ? 1.0f : 0.0f);
}

Planar runProc (bool keyBus, const Planar& key, bool external, float maxCutDb)
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), keyBus ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled());
    prepareProcessor (proc, kFs, 480);
    configure (proc, external, maxCutDb);
    Planar in = makeLoud (2, 3000.0, 0.5f);
    if (keyBus)
        for (const auto& k : key)
            in.push_back (k);
    auto out = processInBlocks (proc, in, 480);
    out.resize (2);
    return out;
}

// Oracle engine (same setup as a fresh processor) driven with the given key; band 3 grTrace.
std::vector<float> oracleGr (const Planar& key)
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
    prepareProcessor (proc, kFs, 480);
    configure (proc, true, 9.0f);
    std::array<sdeq::dsp::BandParams, 4> bands;
    for (int b = 0; b < 4; ++b)
        bands[static_cast<std::size_t> (b)] = sdeq::toBandParams (readBandValues (proc, b));
    auto engine = makeOracleEngine (kFs, bands);

    Planar m = makeLoud (2, 3000.0, 0.5f);
    std::vector<float> gr (static_cast<std::size_t> (kN));
    for (int pos = 0; pos < kN; pos += 480)
    {
        std::array<float*, 2> mp { m[0].data() + pos, m[1].data() + pos };
        std::array<const float*, 2> kp { key[0].data() + pos, key[1].data() + pos };
        std::array<float*, 4> g { nullptr, nullptr, nullptr, gr.data() + pos };
        engine.process (mp.data(), 2, kp.data(), 2, 480, g.data());
    }
    return gr;
}

bool identical (const Planar& a, const Planar& b)
{
    for (std::size_t c = 0; c < a.size(); ++c)
        if (std::memcmp (a[c].data(), b[c].data(), a[c].size() * sizeof (float)) != 0)
            return false;
    return true;
}

} // namespace

TEST_CASE ("plugin_nokey: a silent key (bus enabled, zeros) applies no reduction")
{
    const Planar zeros (2, std::vector<float> (static_cast<std::size_t> (kN), 0.0f));
    const auto gr = oracleGr (zeros);
    for (const float v : gr)
        REQUIRE (v == 0.0f);

    const auto withKey = runProc (true, zeros, true, 9.0f);
    const auto cannotReduce = runProc (true, zeros, true, 0.0f);
    REQUIRE (identical (withKey, cannotReduce));
}

TEST_CASE ("plugin_nokey: control, a loud 3 kHz key reduces the same band")
{
    const auto gr = oracleGr (makeLoud (2, 3000.0, 0.5f));
    float maxGr = 0.0f;
    for (const float v : gr)
        maxGr = std::max (maxGr, v);
    std::printf ("plugin_nokey control: max GR with loud key = %.3f dB\n", maxGr);
    REQUIRE (maxGr > 3.0f);

    const Planar loud = makeLoud (2, 3000.0, 0.5f);
    REQUIRE (! identical (runProc (true, loud, true, 9.0f), runProc (true, loud, true, 0.0f)));
}

TEST_CASE ("plugin_nokey: bus disabled, an External band equals the same band on Internal")
{
    const Planar none;
    REQUIRE (identical (runProc (false, none, true, 9.0f), runProc (false, none, false, 9.0f)));
}

TEST_CASE ("plugin_nokey: an Internal band ignores an enabled key bus")
{
    // Quiet key: a band that listened to it would not cut. (A loud key could saturate the band at
    // max cut exactly like the main signal does, and hide the difference.)
    const Planar quiet = makeLoud (2, 100.0, 0.001f);
    const Planar without = runProc (false, Planar {}, false, 9.0f);
    REQUIRE (identical (runProc (true, quiet, false, 9.0f), without));
    REQUIRE_FALSE (identical (without, runProc (false, Planar {}, false, 0.0f)));
}
