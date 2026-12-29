// Listen: the plugin plays what one band's detector hears. The reference is a band-pass built in
// this file and run over the band's own key, compared bit for bit.

#include "plugin_test_helpers.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <numbers>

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

Planar noise (int channels, unsigned seed)
{
    Planar out (static_cast<std::size_t> (channels), std::vector<float> (static_cast<std::size_t> (kN)));
    for (auto& ch : out)
        for (auto& s : ch)
        {
            seed = seed * 1664525u + 1013904223u;
            s = 0.5f * (static_cast<float> (seed >> 8) / 8388608.0f - 1.0f);
        }
    return out;
}

std::vector<float> cosine (double hz, float amp)
{
    std::vector<float> out (static_cast<std::size_t> (kN));
    for (int i = 0; i < kN; ++i)
        out[static_cast<std::size_t> (i)] = amp * static_cast<float> (std::cos (2.0 * std::numbers::pi * hz * i / kFs));
    return out;
}

Planar join (Planar main, const Planar& key)
{
    main.insert (main.end(), key.begin(), key.end());
    return main;
}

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

Planar slice (const Planar& p, int from, int to)
{
    Planar r;
    for (const auto& ch : p)
        r.emplace_back (ch.begin() + from, ch.begin() + to);
    return r;
}

void append (Planar& dst, const Planar& src)
{
    if (dst.empty())
        dst.resize (src.size());
    for (std::size_t c = 0; c < dst.size(); ++c)
        dst[c].insert (dst[c].end(), src[c].begin(), src[c].end());
}

float peak (const std::vector<float>& x)
{
    float m = 0.0f;
    for (const float s : x)
        m = std::max (m, std::abs (s));
    return m;
}

float largestStep (const std::vector<float>& x)
{
    float m = 0.0f;
    for (std::size_t i = 1; i < x.size(); ++i)
        m = std::max (m, std::abs (x[i] - x[i - 1]));
    return m;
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
    const auto main = noise (2, 1u);
    const auto key = noise (2, 2u);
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
    const auto main = noise (2, 3u);
    const auto key = noise (2, 4u);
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
        const auto main = noise (2, 5u);
        REQUIRE (listenTo (p, kStereo, kNoBus, main)[1] == detectorHears (p, 0, main[1]));
    }
    SECTION ("a silent sidechain is heard as silence")
    {
        const auto out = listenTo (p, kStereo, kStereo, join (noise (2, 6u), Planar (2, std::vector<float> (kN, 0.0f))));
        REQUIRE (peak (out[0]) == 0.0f);
        REQUIRE (peak (out[1]) == 0.0f);
    }
    SECTION ("mono track, stereo key: the average of both sides")
    {
        const auto key = noise (2, 7u);
        const auto out = listenTo (p, kMono, kStereo, join (noise (1, 8u), key));
        const auto l = detectorHears (p, 0, key[0]);
        const auto r = detectorHears (p, 0, key[1]);
        for (std::size_t i = 0; i < l.size(); ++i)
            REQUIRE (out[0][i] == static_cast<float> (0.5 * (static_cast<double> (l[i]) + static_cast<double> (r[i]))));
    }
    SECTION ("stereo track, mono key: the key on both sides")
    {
        const auto key = noise (1, 9u);
        const auto out = listenTo (p, kStereo, kMono, join (noise (2, 10u), key));
        REQUIRE (out[0] == detectorHears (p, 0, key[0]));
        REQUIRE (out[1] == out[0]);
    }
    SECTION ("a key with non-finite samples stays finite")
    {
        auto key = noise (2, 11u);
        key[0][500] = std::numeric_limits<float>::quiet_NaN();
        key[1][900] = std::numeric_limits<float>::infinity();
        const auto out = listenTo (p, kStereo, kStereo, join (noise (2, 12u), key));
        for (int c = 0; c < 2; ++c)
            for (const float s : out[static_cast<std::size_t> (c)])
                REQUIRE (std::isfinite (s));
    }
}

TEST_CASE ("plugin_listen: switching between sources never clicks")
{
    PluginFixture fx;
    const Planar audio { cosine (200.0, 0.5f), cosine (200.0, 0.5f), cosine (1000.0, 0.4f), cosine (1000.0, 0.4f) };

    // Settled runs of each signal give the largest step any of them makes by itself.
    float allowed = 0.0f;
    std::array<std::vector<float>, 3> settled;
    for (const auto target : { ListenTarget::Off, ListenTarget::Band1, ListenTarget::Band2 })
    {
        SidechainEQAudioProcessor p;
        prepareTwoBands (p, target);
        auto& run = settled[static_cast<std::size_t> (target)];
        run = slice (processInBlocks (p, audio, 480), kN / 4, kN)[0];
        allowed = std::max (allowed, largestStep (run) + peak (run) / 240.0f);  // plus a 5 ms ramp at 48 kHz
    }
    REQUIRE (settled[0] != settled[1]);
    REQUIRE (settled[1] != settled[2]);

    SidechainEQAudioProcessor p;
    prepareTwoBands (p, ListenTarget::Off);
    Planar out;
    int from = 0;
    // 2400 samples = whole periods of both tones, so every switch lands on their peaks.
    for (const auto target : { ListenTarget::Off, ListenTarget::Band1, ListenTarget::Band2, ListenTarget::Off })
    {
        p.setListenTarget (target);
        append (out, processInBlocks (p, slice (audio, from, from + 2400), 480));
        from += 2400;
    }
    const auto switched = std::vector<float> (out[0].begin() + 2300, out[0].end());
    REQUIRE (largestStep (switched) <= allowed * 1.001f);
    // Each segment did end on the signal it asked for.
    const auto tail = [&] (int segment) { return std::vector<float> (out[0].begin() + segment * 2400 + 2000, out[0].begin() + (segment + 1) * 2400); };
    REQUIRE (std::abs (peak (tail (1)) - peak (settled[1])) < 0.01f);
    REQUIRE (std::abs (peak (tail (2)) - peak (settled[2])) < 0.01f);
}

TEST_CASE ("plugin_listen: the output does not depend on the block size")
{
    PluginFixture fx;
    const auto audio = join (noise (2, 13u), noise (2, 14u));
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
    const auto main = noise (2, 15u);
    const auto key = noise (2, 16u);
    SidechainEQAudioProcessor p;
    setParam (p, ids::toJuceString (ids::kMonitor), 1.0f);
    setParam (p, ids::toJuceString (ids::kOutputGain), 6.0f);
    prepareTwoBands (p, ListenTarget::Band2);
    REQUIRE (processInBlocks (p, join (main, key), 480)[0] == detectorHears (p, 1, main[0]));
}

TEST_CASE ("plugin_listen: Bypass wins over Listen")
{
    PluginFixture fx;
    const auto audio = join (noise (2, 17u), noise (2, 18u));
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
    const auto audio = join (noise (2, 19u), noise (2, 20u));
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
    const auto audio = join (noise (2, 21u), noise (2, 22u));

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
    for (const int bad : { -1, 5, 1000 })
    {
        p.setListenTarget (ListenTarget::Band1);
        p.setListenTarget (static_cast<ListenTarget> (bad));
        REQUIRE (p.listenTarget() == ListenTarget::Off);
    }
}
