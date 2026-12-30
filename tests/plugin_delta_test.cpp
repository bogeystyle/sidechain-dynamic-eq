// Delta: the plugin plays only what the EQ changes. The reference is the input minus the output of
// an identical processor with Delta off, compared bit for bit.

#include "plugin_signals.h"

#include <cmath>
#include <limits>

namespace {

using namespace sdeq::test;
using sdeq::ListenTarget;
namespace ids = sdeq::params;

constexpr double kFs = 48000.0;
constexpr int kN = 9600;

const auto kMono = juce::AudioChannelSet::mono();
const auto kStereo = juce::AudioChannelSet::stereo();

void setBand (SidechainEQAudioProcessor& p, int band, bool external, float type, float freqHz, float gainDb, float thresholdDb)
{
    setParam (p, ids::bandParamId (band, ids::kOn), 1.0f);
    setParam (p, ids::bandParamId (band, ids::kKey), external ? 1.0f : 0.0f);
    setParam (p, ids::bandParamId (band, ids::kType), type);
    setParam (p, ids::bandParamId (band, ids::kFreq), freqHz);
    setParam (p, ids::bandParamId (band, ids::kGain), gainDb);
    setParam (p, ids::bandParamId (band, ids::kThresh), thresholdDb);
}

// Two ducking bands (one keyed by the sidechain), one static boost and one static cut.
void configure (SidechainEQAudioProcessor& p, const juce::AudioChannelSet& mainSet, bool bandsOn = true)
{
    setLayout (p, mainSet, kStereo);
    if (! bandsOn)
        return;
    setBand (p, 0, true, 0.0f, 3000.0f, 0.0f, -50.0f);
    setBand (p, 1, false, 1.0f, 200.0f, 0.0f, -50.0f);
    setBand (p, 2, false, 2.0f, 8000.0f, 6.0f, 0.0f);
    setBand (p, 3, false, 0.0f, 800.0f, -4.0f, 0.0f);
}

Planar run (SidechainEQAudioProcessor& p, ListenTarget target, const Planar& audio, int blockSize = 480)
{
    p.setListenTarget (target);
    prepareProcessor (p, kFs, blockSize);
    return processInBlocks (p, audio, blockSize);
}

// Broadband main plus a key that comes in bursts, so the ducking starts and stops.
Planar mainAndBursts (int mainChannels, unsigned seed)
{
    auto key = noise (2, seed + 100u, kN);
    for (auto& ch : key)
        for (int i = 0; i < kN; ++i)
            if ((i / 1200) % 2 == 0)
                ch[static_cast<std::size_t> (i)] = 0.0f;
    return join (noise (mainChannels, seed, kN), key);
}

std::vector<float> difference (const std::vector<float>& input, const std::vector<float>& processed)
{
    std::vector<float> out (input.size());
    for (std::size_t i = 0; i < input.size(); ++i)
        out[i] = static_cast<float> (static_cast<double> (input[i]) - static_cast<double> (processed[i]));
    return out;
}

double rmsDbfs (const std::vector<float>& x)
{
    double sum = 0.0;
    for (const float s : x)
        sum += static_cast<double> (s) * static_cast<double> (s);
    return 10.0 * std::log10 (sum / static_cast<double> (x.size()) + 1.0e-30);
}

} // namespace

TEST_CASE ("plugin_delta: the output is exactly the input minus the processed signal")
{
    PluginFixture fx;
    for (const int channels : { 1, 2 })
    {
        const auto audio = mainAndBursts (channels, 1u);
        const auto& layout = channels == 1 ? kMono : kStereo;
        SidechainEQAudioProcessor normal;
        configure (normal, layout);
        const auto processed = run (normal, ListenTarget::Off, audio);
        for (const int blockSize : { 7, 64, 480 })
        {
            CAPTURE (channels, blockSize);
            SidechainEQAudioProcessor p;
            configure (p, layout);
            const auto delta = run (p, ListenTarget::Delta, audio, blockSize);
            for (std::size_t c = 0; c < static_cast<std::size_t> (channels); ++c)
            {
                const auto expected = difference (audio[c], processed[c]);
                REQUIRE (rmsDbfs (expected) > -40.0);  // the comparison is not silence against silence
                REQUIRE (delta[c] == expected);
            }
        }
    }
}

TEST_CASE ("plugin_delta: silent when no band is on")
{
    PluginFixture fx;
    SidechainEQAudioProcessor p;
    configure (p, kStereo, false);
    const auto out = run (p, ListenTarget::Delta, mainAndBursts (2, 2u));
    REQUIRE (peak (out[0]) == 0.0f);
    REQUIRE (peak (out[1]) == 0.0f);
}

TEST_CASE ("plugin_delta: Monitor and Output Gain leave it alone")
{
    PluginFixture fx;
    const auto audio = mainAndBursts (2, 3u);
    SidechainEQAudioProcessor normal, changed;
    configure (normal, kStereo);
    configure (changed, kStereo);
    setParam (changed, ids::toJuceString (ids::kOutputGain), 6.0f);
    setParam (changed, ids::toJuceString (ids::kMonitor), 2.0f);
    const auto processed = run (normal, ListenTarget::Off, audio);
    REQUIRE (run (changed, ListenTarget::Delta, audio)[0] == difference (audio[0], processed[0]));
}

TEST_CASE ("plugin_delta: Bypass wins over it and offline renders ignore it")
{
    PluginFixture fx;
    const auto audio = mainAndBursts (2, 4u);
    SidechainEQAudioProcessor normal, bypassed, offline, realtime;
    for (auto* p : { &normal, &bypassed, &offline, &realtime })
        configure (*p, kStereo);
    const auto processed = run (normal, ListenTarget::Off, audio);
    REQUIRE (run (realtime, ListenTarget::Delta, audio)[0] == difference (audio[0], processed[0]));

    setParam (bypassed, ids::toJuceString (ids::kBypass), 1.0f);
    REQUIRE (run (bypassed, ListenTarget::Delta, audio)[0] == audio[0]);

    offline.setNonRealtime (true);
    REQUIRE (run (offline, ListenTarget::Delta, audio)[0] == processed[0]);
}

TEST_CASE ("plugin_delta: a reopened project always plays the full track")
{
    PluginFixture fx;
    SidechainEQAudioProcessor p;
    configure (p, kStereo);
    juce::MemoryBlock off, on;
    p.getStateInformation (off);
    p.setListenTarget (ListenTarget::Delta);
    REQUIRE (p.listenTarget() == ListenTarget::Delta);
    p.getStateInformation (on);
    REQUIRE (off == on);  // nothing about Delta is saved
    p.setStateInformation (on.getData(), static_cast<int> (on.getSize()));
    REQUIRE (p.listenTarget() == ListenTarget::Off);
}

TEST_CASE ("plugin_delta: non-finite input stays finite")
{
    PluginFixture fx;
    auto audio = mainAndBursts (2, 5u);
    audio[0][500] = std::numeric_limits<float>::quiet_NaN();
    audio[1][900] = std::numeric_limits<float>::infinity();
    SidechainEQAudioProcessor p;
    configure (p, kStereo);
    const auto out = run (p, ListenTarget::Delta, audio);
    REQUIRE (peak (slice (out, 2000, kN)[0]) > 0.01f);
    for (std::size_t c = 0; c < 2; ++c)
        for (const float s : out[c])
            REQUIRE (std::isfinite (s));
}
