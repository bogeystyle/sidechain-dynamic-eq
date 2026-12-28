#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <random>
#include <vector>

#include "plugin_test_helpers.h"

namespace {

using sdeq::test::Planar;

Planar makeNoise (std::size_t channels, std::size_t numSamples)
{
    std::mt19937 rng (12345u);
    std::uniform_real_distribution<float> dist (-0.5f, 0.5f);
    Planar planar (channels, std::vector<float> (numSamples));
    for (auto& ch : planar)
        for (auto& s : ch)
            s = dist (rng);
    return planar;
}

} // namespace

TEST_CASE ("plugin_host_props: zero latency and zero tail at 44.1, 48 and 96 kHz")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
    {
        sdeq::test::setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
        sdeq::test::prepareProcessor (proc, fs, 512);
        CHECK (proc.getLatencySamples() == 0);
        CHECK (proc.getTailLengthSeconds() == 0.0);
    }
}

TEST_CASE ("plugin_host_props: all bands off is bit-identical pass-through")
{
    sdeq::test::PluginFixture fixture;
    constexpr std::size_t n = 48000;

    SECTION ("stereo main + stereo key")
    {
        SidechainEQAudioProcessor proc;
        sdeq::test::setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
        sdeq::test::prepareProcessor (proc, 48000.0, 480);
        const Planar in = makeNoise (4, n);
        const Planar out = sdeq::test::processInBlocks (proc, in, 480);
        REQUIRE (out.size() == in.size());
        for (std::size_t c = 0; c < 2; ++c)
            CHECK (std::memcmp (in[c].data(), out[c].data(), n * sizeof (float)) == 0);
    }

    SECTION ("mono main + disabled key")
    {
        SidechainEQAudioProcessor proc;
        sdeq::test::setLayout (proc, juce::AudioChannelSet::mono(), juce::AudioChannelSet::disabled());
        sdeq::test::prepareProcessor (proc, 48000.0, 480);
        const Planar in = makeNoise (1, n);
        const Planar out = sdeq::test::processInBlocks (proc, in, 480);
        REQUIRE (out.size() == in.size());
        CHECK (std::memcmp (in[0].data(), out[0].data(), n * sizeof (float)) == 0);
    }
}

TEST_CASE ("plugin_host_props: invalid sample rates still give finite output (IN-02)")
{
    sdeq::test::PluginFixture fixture;
    const double bad[] { 0.0, -48000.0, std::numeric_limits<double>::quiet_NaN() };
    for (const double fs : bad)
    {
        INFO ("sampleRate " << fs);
        SidechainEQAudioProcessor proc;
        sdeq::test::setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
        sdeq::test::prepareProcessor (proc, fs, 480);
        for (int b = 1; b <= 4; ++b)
            sdeq::test::setParam (proc, "b" + juce::String (b) + "_on", 1.0f);

        bool allFinite = true;
        for (int seg = 0; seg < 10; ++seg)
        {
            proc.getBypassParameter()->setValueNotifyingHost ((seg % 2) != 0 ? 1.0f : 0.0f);
            const Planar out = sdeq::test::processInBlocks (proc, makeNoise (4, 4800), 480);
            for (const auto& ch : out)
                for (const float s : ch)
                    allFinite = allFinite && std::isfinite (s);
        }
        CHECK (allFinite);
    }
}

TEST_CASE ("plugin_host_props: invalid sample rates fall back to a 10 ms bypass ramp (IN-02)")
{
    sdeq::test::PluginFixture fixture;
    const double bad[] { 0.0, -48000.0, std::numeric_limits<double>::quiet_NaN() };
    for (const double fs : bad)
    {
        INFO ("sampleRate " << fs);
        SidechainEQAudioProcessor proc;
        sdeq::test::setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
        sdeq::test::prepareProcessor (proc, fs, 480);
        sdeq::test::setParam (proc, "output_gain", -12.0f);

        const Planar dc (4, std::vector<float> (480, 0.5f));
        (void) sdeq::test::processInBlocks (proc, dc, 480); // settle: wet = 0.5 * 10^(-12/20)
        const float wet = sdeq::test::processInBlocks (proc, dc, 480)[0][479];
        REQUIRE (wet < 0.2f);

        proc.getBypassParameter()->setValueNotifyingHost (1.0f);
        const auto out = sdeq::test::processInBlocks (proc, dc, 480)[0];
        float prev = wet - 1e-4f;
        for (const float s : out)
        {
            CHECK (std::isfinite (s));
            CHECK (s >= prev - 1e-5f); // monotone wet -> dry, no overshoot below wet
            CHECK (s <= 0.5f + 1e-5f);
            prev = s;
        }
        CHECK (out[50] > wet + 0.01f);
        CHECK (out[50] < 0.5f - 0.01f); // still ramping 50 samples in (48 kHz fallback: 480-sample ramp)
    }
}
