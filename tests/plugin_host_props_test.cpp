#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstring>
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
