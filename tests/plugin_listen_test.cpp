// Listen: the plugin plays what one band's detector hears. The reference is a band-pass built in
// this file and run over the band's own key, compared bit for bit.

#include "plugin_signals.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

#include "dsp/Svf.h"

namespace {

using namespace sdeq::test;
using sdeq::ListenTarget;
namespace ids = sdeq::params;

constexpr double kFs = 48000.0;
constexpr int kN = 9600;

const auto kMono = juce::AudioChannelSet::mono();
const auto kStereo = juce::AudioChannelSet::stereo();
const auto kNoBus = juce::AudioChannelSet::disabled();

// A band that really changes the audio when it is on, so Listen cannot pass by accident.
void configureBand (SidechainEQAudioProcessor& p, int band, bool on, bool external, float freqHz, float q = 1.0f)
{
    setParam (p, ids::bandParamId (band, ids::kOn), on ? 1.0f : 0.0f);
    setParam (p, ids::bandParamId (band, ids::kKey), external ? 1.0f : 0.0f);
    setParam (p, ids::bandParamId (band, ids::kFreq), freqHz);
    setParam (p, ids::bandParamId (band, ids::kQ), q);
    setParam (p, ids::bandParamId (band, ids::kGain), 6.0f);
    setParam (p, ids::bandParamId (band, ids::kThresh), -50.0f);
}

// What the detector of a band hears of one key channel.
std::vector<float> detectorHears (SidechainEQAudioProcessor& p, int band, const std::vector<float>& key)
{
    const auto params = sdeq::toBandParams (readBandValues (p, band));
    sdeq::dsp::SvfDesign design;
    design.setup (sdeq::dsp::FilterType::BandPass, kFs, params.detectorFollowsBand ? params.freqHz : params.detectorFreqHz,
                  params.q, 0.0);
    sdeq::dsp::SvfState state;
    std::vector<float> out (key.size());
    for (std::size_t i = 0; i < key.size(); ++i)
        out[i] = static_cast<float> (sdeq::dsp::tick (design.coeffs(), state, static_cast<double> (key[i])));
    return out;
}

// Fresh processor with band 1 external at 1 kHz and band 2 internal at 200 Hz, both on.
void prepareTwoBands (SidechainEQAudioProcessor& p, ListenTarget target)
{
    setLayout (p, kStereo, kStereo);
    configureBand (p, 0, true, true, 1000.0f);
    configureBand (p, 1, true, false, 200.0f);
    p.setListenTarget (target);
    prepareProcessor (p, kFs, 480);
}

} // namespace

TEST_CASE ("plugin_listen: the output is the band-passed key, with the band on or off")
{
    PluginFixture fx;
    const auto main = noise (2, 1u, kN);
    const auto key = noise (2, 2u, kN);
    for (const bool on : { true, false })
        for (const bool external : { true, false })
        {
            CAPTURE (on, external);
            SidechainEQAudioProcessor p;
            setLayout (p, kStereo, kStereo);
            configureBand (p, 2, on, external, 3000.0f, 2.0f);
            p.setListenTarget (ListenTarget::Band3);
            prepareProcessor (p, kFs, 480);
            const auto out = processInBlocks (p, join (main, key), 480);
            const auto& heard = external ? key : main;
            REQUIRE (out[0] == detectorHears (p, 2, heard[0]));
            REQUIRE (out[1] == detectorHears (p, 2, heard[1]));
        }
}

TEST_CASE ("plugin_listen: a detector with its own frequency is heard at that frequency")
{
    PluginFixture fx;
    const auto main = noise (2, 3u, kN);
    const auto key = noise (2, 4u, kN);
    SidechainEQAudioProcessor p;
    setLayout (p, kStereo, kStereo);
    configureBand (p, 0, true, true, 1000.0f);
    setParam (p, ids::bandParamId (0, ids::kDetFollow), 0.0f);
    setParam (p, ids::bandParamId (0, ids::kDetFreq), 6000.0f);
    p.setListenTarget (ListenTarget::Band1);
    prepareProcessor (p, kFs, 480);
    REQUIRE (processInBlocks (p, join (main, key), 480)[0] == detectorHears (p, 0, key[0]));
}

TEST_CASE ("plugin_listen: missing, silent and mismatched keys")
{
    PluginFixture fx;
    const auto listenTo = [] (SidechainEQAudioProcessor& p, const juce::AudioChannelSet& main,
                              const juce::AudioChannelSet& key, const Planar& audio)
    {
        setLayout (p, main, key);
        configureBand (p, 0, true, true, 1000.0f);
        p.setListenTarget (ListenTarget::Band1);
        prepareProcessor (p, kFs, 480);
        return processInBlocks (p, audio, 480);
    };
    SidechainEQAudioProcessor p;

    SECTION ("no sidechain: the band listens to the track itself")
    {
        const auto main = noise (2, 5u, kN);
        REQUIRE (listenTo (p, kStereo, kNoBus, main)[1] == detectorHears (p, 0, main[1]));
    }
    SECTION ("a silent sidechain is heard as silence")
    {
        const auto out = listenTo (p, kStereo, kStereo, join (noise (2, 6u, kN), Planar (2, std::vector<float> (kN, 0.0f))));
        REQUIRE (peak (out[0]) == 0.0f);
        REQUIRE (peak (out[1]) == 0.0f);
    }
    SECTION ("mono track, stereo key: the average of both sides")
    {
        const auto key = noise (2, 7u, kN);
        const auto out = listenTo (p, kMono, kStereo, join (noise (1, 8u, kN), key));
        const auto l = detectorHears (p, 0, key[0]);
        const auto r = detectorHears (p, 0, key[1]);
        for (std::size_t i = 0; i < l.size(); ++i)
            REQUIRE (out[0][i] == static_cast<float> (0.5 * (static_cast<double> (l[i]) + static_cast<double> (r[i]))));
    }
    SECTION ("stereo track, mono key: the key on both sides")
    {
        const auto key = noise (1, 9u, kN);
        const auto out = listenTo (p, kStereo, kMono, join (noise (2, 10u, kN), key));
        REQUIRE (out[0] == detectorHears (p, 0, key[0]));
        REQUIRE (out[1] == out[0]);
    }
    SECTION ("a key with non-finite samples stays finite")
    {
        auto key = noise (2, 11u, kN);
        key[0][500] = std::numeric_limits<float>::quiet_NaN();
        key[1][900] = std::numeric_limits<float>::infinity();
        const auto out = listenTo (p, kStereo, kStereo, join (noise (2, 12u, kN), key));
        for (int c = 0; c < 2; ++c)
            for (const float s : out[static_cast<std::size_t> (c)])
                REQUIRE (std::isfinite (s));
    }
}

TEST_CASE ("plugin_listen: switching between sources never clicks")
{
    PluginFixture fx;
    // 2400 samples = whole periods of both tones, so every switch lands on their peaks.
    constexpr int kSegment = 2400;
    const std::vector<ListenTarget> sequence { ListenTarget::Off,   ListenTarget::Band1, ListenTarget::Band2, ListenTarget::Delta,
                                               ListenTarget::Band1, ListenTarget::Delta, ListenTarget::Off };
    const int length = kSegment * static_cast<int> (sequence.size());
    const auto low = cosine (200.0, 0.5f, kFs, length);
    const auto high = cosine (1000.0, 0.4f, kFs, length);
    const Planar audio { low, low, high, high };

    // Settled runs of each signal give the largest step any of them makes by itself.
    float allowed = 0.0f;
    std::map<ListenTarget, std::vector<float>> settled;
    for (const auto target : { ListenTarget::Off, ListenTarget::Band1, ListenTarget::Band2, ListenTarget::Delta })
    {
        SidechainEQAudioProcessor p;
        prepareTwoBands (p, target);
        auto& run = settled[target];
        run = slice (processInBlocks (p, audio, 480), kSegment, length)[0];
        allowed = std::max (allowed, largestStep (run) + peak (run) / 240.0f);  // plus a 5 ms ramp at 48 kHz
        for (const auto& [other, signal] : settled)
            REQUIRE ((other == target || signal != run));
    }

    SidechainEQAudioProcessor p;
    prepareTwoBands (p, ListenTarget::Off);
    Planar out;
    int from = 0;
    for (const auto target : sequence)
    {
        p.setListenTarget (target);
        append (out, processInBlocks (p, slice (audio, from, from + kSegment), 480));
        from += kSegment;
        // The segment did end on the signal it asked for.
        const auto tail = std::vector<float> (out[0].end() - 400, out[0].end());
        REQUIRE (std::abs (peak (tail) - peak (settled[target])) < 0.01f);
    }
    REQUIRE (largestStep (std::vector<float> (out[0].begin() + kSegment - 100, out[0].end())) <= allowed * 1.001f);
}

TEST_CASE ("plugin_listen: the output does not depend on the block size")
{
    PluginFixture fx;
    const auto audio = join (noise (2, 13u, kN), noise (2, 14u, kN));
    const auto runAt = [&] (int blockSize)
    {
        SidechainEQAudioProcessor p;
        prepareTwoBands (p, ListenTarget::Off);
        auto out = processInBlocks (p, slice (audio, 0, 3001), blockSize);
        p.setListenTarget (ListenTarget::Band1);
        append (out, processInBlocks (p, slice (audio, 3001, 6003), blockSize));
        p.setListenTarget (ListenTarget::Off);
        append (out, processInBlocks (p, slice (audio, 6003, kN), blockSize));
        return slice (out, 0, kN);
    };
    const auto reference = runAt (480);
    SidechainEQAudioProcessor plain;
    prepareTwoBands (plain, ListenTarget::Off);
    REQUIRE (reference[0] != processInBlocks (plain, audio, 480)[0]);
    for (const int size : { 1, 7, 16, 64 })
    {
        CAPTURE (size);
        const auto out = runAt (size);
        REQUIRE (out[0] == reference[0]);
        REQUIRE (out[1] == reference[1]);
    }
}

TEST_CASE ("plugin_listen: Monitor and Output Gain leave the listened signal alone")
{
    PluginFixture fx;
    const auto main = noise (2, 15u, kN);
    const auto key = noise (2, 16u, kN);
    SidechainEQAudioProcessor p;
    setParam (p, ids::toJuceString (ids::kMonitor), 1.0f);
    setParam (p, ids::toJuceString (ids::kOutputGain), 6.0f);
    prepareTwoBands (p, ListenTarget::Band2);
    REQUIRE (processInBlocks (p, join (main, key), 480)[0] == detectorHears (p, 1, main[0]));
}

TEST_CASE ("plugin_listen: Bypass wins over Listen")
{
    PluginFixture fx;
    const auto audio = join (noise (2, 17u, kN), noise (2, 18u, kN));
    SidechainEQAudioProcessor p;
    setParam (p, ids::toJuceString (ids::kBypass), 1.0f);
    prepareTwoBands (p, ListenTarget::Band1);
    const auto out = processInBlocks (p, audio, 480);
    REQUIRE (out[0] == audio[0]);
    REQUIRE (out[1] == audio[1]);
}

TEST_CASE ("plugin_listen: an offline render gets the normal sound from its first sample")
{
    PluginFixture fx;
    const auto audio = join (noise (2, 19u, kN), noise (2, 20u, kN));
    SidechainEQAudioProcessor listening, normal, realtime;
    prepareTwoBands (normal, ListenTarget::Off);
    prepareTwoBands (realtime, ListenTarget::Band1);
    listening.setNonRealtime (true);
    prepareTwoBands (listening, ListenTarget::Band1);
    const auto expected = processInBlocks (normal, audio, 480);
    REQUIRE (processInBlocks (listening, audio, 480)[0] == expected[0]);
    REQUIRE (processInBlocks (realtime, audio, 480)[0] != expected[0]);
}

TEST_CASE ("plugin_listen: a reopened project always plays the full track")
{
    PluginFixture fx;
    const auto audio = join (noise (2, 21u, kN), noise (2, 22u, kN));

    SidechainEQAudioProcessor source;
    REQUIRE (source.listenTarget() == ListenTarget::Off);
    prepareTwoBands (source, ListenTarget::Off);
    juce::MemoryBlock off, on;
    source.getStateInformation (off);
    source.setListenTarget (ListenTarget::Band2);
    source.getStateInformation (on);
    REQUIRE (off == on);  // nothing about Listen is saved

    SidechainEQAudioProcessor normal;
    prepareTwoBands (normal, ListenTarget::Off);
    const auto expected = processInBlocks (normal, audio, 480);

    SidechainEQAudioProcessor reopened, listening;
    setLayout (listening, kStereo, kStereo);
    listening.setListenTarget (ListenTarget::Band4);
    setLayout (reopened, kStereo, kStereo);
    for (auto* p : { &reopened, &listening })
    {
        p->setStateInformation (on.getData(), static_cast<int> (on.getSize()));
        REQUIRE (p->listenTarget() == ListenTarget::Off);
        prepareProcessor (*p, kFs, 480);
        REQUIRE (processInBlocks (*p, audio, 480)[0] == expected[0]);
    }
}

TEST_CASE ("plugin_listen: a target outside the list means Off")
{
    PluginFixture fx;
    SidechainEQAudioProcessor p;
    for (const int bad : { -1, 6, 1000 })
    {
        p.setListenTarget (ListenTarget::Band1);
        p.setListenTarget (static_cast<ListenTarget> (bad));
        REQUIRE (p.listenTarget() == ListenTarget::Off);
    }
}
