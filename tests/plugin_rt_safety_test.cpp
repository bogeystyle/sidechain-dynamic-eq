// Audio-thread safety evidence. Limits: the allocation counter sees operator new/delete only, not
// raw malloc (for example JUCE HeapBlock). That gap is covered by construction (fixed std::array
// scratch, cached atomics) and by the grep gate over processBlock, Smoothing.h and ParamMap.h.

#include "alloc_counter.h"
#include "plugin_test_helpers.h"

#include <chrono>
#include <cmath>
#include <cstdio>

namespace {

using namespace sdeq::test;
namespace ids = sdeq::params;

struct Layout
{
    const char* name;
    juce::AudioChannelSet main;
    juce::AudioChannelSet key;
};

void enableAllBands (SidechainEQAudioProcessor& p)
{
    for (int b = 0; b < ids::kNumBands; ++b)
    {
        setParam (p, ids::bandParamId (b, ids::kOn), 1.0f);
        setParam (p, ids::bandParamId (b, ids::kKey), 1.0f);  // External
    }
}

void checkNoAllocations (const Layout& layout)
{
    SidechainEQAudioProcessor proc;
    setLayout (proc, layout.main, layout.key);
    prepareProcessor (proc, 48000.0, 480);
    enableAllBands (proc);

    const int channels = std::max (proc.getTotalNumInputChannels(), proc.getTotalNumOutputChannels());
    Planar data (static_cast<std::size_t> (channels), std::vector<float> (480));
    std::vector<float*> ptrs (data.size());
    for (std::size_t c = 0; c < data.size(); ++c)
        ptrs[c] = data[c].data();
    juce::AudioBuffer<float> buffer (ptrs.data(), channels, 480);
    juce::MidiBuffer midi;

    unsigned seed = 12345u;
    const auto refill = [&]
    {
        for (auto& ch : data)
            for (auto& s : ch)
            {
                seed = seed * 1664525u + 1013904223u;
                s = 0.5f * (static_cast<float> (seed >> 8) / 8388608.0f - 1.0f);
            }
    };

    long total = 0;
    for (int block = 0; block < 1010; ++block)
    {
        refill();
        if (block % 10 == 0)  // outside the counting scope
        {
            setParam (proc, ids::bandParamId (block / 10 % 4, ids::kGain), (block / 10 % 2 == 0) ? -9.0f : 5.0f);
            setParam (proc, ids::bandParamId (block / 10 % 4, ids::kFreq), 300.0f + 20.0f * static_cast<float> (block / 10 % 50));
            setParam (proc, ids::toJuceString (ids::kOutputGain), (block / 10 % 2 == 0) ? 2.0f : -2.0f);
        }
        const long start = gAllocCount.load();
        {
            NoAllocScope scope;
            proc.processBlock (buffer, midi);
        }
        if (block >= 10)  // first 10 blocks are warm-up
            total += allocationsSince (start);
    }
    INFO (layout.name);
    REQUIRE (total == 0);
    std::printf ("plugin_rt_safety: %s allocations over 1000 blocks = %ld\n", layout.name, total);
}

} // namespace

TEST_CASE ("plugin_rt_safety: the allocation counter sees operator new")
{
    const long start = gAllocCount.load();
    {
        NoAllocScope scope;
        int* volatile p = new int (3);  // volatile: the compiler may not elide the allocation
        delete p;
    }
    REQUIRE (allocationsSince (start) >= 1);
}

TEST_CASE ("plugin_rt_safety: no allocations, stereo with stereo key")
{
    PluginFixture fx;
    checkNoAllocations ({ "stereo+stereo key", juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo() });
}

TEST_CASE ("plugin_rt_safety: no allocations, stereo without key")
{
    PluginFixture fx;
    checkNoAllocations ({ "stereo+no key", juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled() });
}

TEST_CASE ("plugin_rt_safety: no allocations, mono with mono key")
{
    PluginFixture fx;
    checkNoAllocations ({ "mono+mono key", juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono() });
}

TEST_CASE ("plugin_rt_safety: no allocations, mono without key")
{
    PluginFixture fx;
    checkNoAllocations ({ "mono+no key", juce::AudioChannelSet::mono(), juce::AudioChannelSet::disabled() });
}

TEST_CASE ("plugin_rt_safety: no allocations while switching what is listened to")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
    prepareProcessor (proc, 48000.0, 480);
    enableAllBands (proc);

    Planar data (4, std::vector<float> (480, 0.1f));
    std::vector<float*> ptrs { data[0].data(), data[1].data(), data[2].data(), data[3].data() };
    juce::AudioBuffer<float> buffer (ptrs.data(), 4, 480);
    juce::MidiBuffer midi;

    long total = 0;
    for (int block = 0; block < 100; ++block)
    {
        proc.setListenTarget (static_cast<sdeq::ListenTarget> (block / 3 % 6));  // outside the counting scope
        const long start = gAllocCount.load();
        {
            NoAllocScope scope;
            proc.processBlock (buffer, midi);
        }
        total += allocationsSince (start);
    }
    REQUIRE (total == 0);
}

TEST_CASE ("plugin_rt_safety: no allocations while feeding a reader, or when the feeds are full")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
    prepareProcessor (proc, 48000.0, 480);
    enableAllBands (proc);
    proc.uiBus().setReaderActive (true);

    Planar data (4, std::vector<float> (480, 0.1f));
    std::vector<float*> ptrs { data[0].data(), data[1].data(), data[2].data(), data[3].data() };
    juce::AudioBuffer<float> buffer (ptrs.data(), 4, 480);
    juce::MidiBuffer midi;

    const long start = gAllocCount.load();
    {
        NoAllocScope scope;
        for (int block = 0; block < 200; ++block)  // 96,000 samples into feeds that hold 32,767
            proc.processBlock (buffer, midi);
    }
    REQUIRE (allocationsSince (start) == 0);
    REQUIRE (proc.uiBus().output.dropped() > 0);
}

TEST_CASE ("plugin_rt_safety: tick cost")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled());
    prepareProcessor (proc, 48000.0, 480);
    enableAllBands (proc);

    constexpr int blocks = 1000;  // 10 s of 48 kHz audio
    Planar data (2, std::vector<float> (480));
    std::vector<float*> ptrs { data[0].data(), data[1].data() };
    juce::AudioBuffer<float> buffer (ptrs.data(), 2, 480);
    juce::MidiBuffer midi;

    double seconds = 0.0;
    unsigned seed = 7u;
    for (int block = 0; block < blocks; ++block)
    {
        for (auto& ch : data)
            for (auto& s : ch)
            {
                seed = seed * 1664525u + 1013904223u;
                s = 0.5f * (static_cast<float> (seed >> 8) / 8388608.0f - 1.0f);
            }
        for (int b = 0; b < ids::kNumBands; ++b)  // every tick redesigns filters
        {
            const float phase = 0.01f * static_cast<float> (block) + static_cast<float> (b);
            setParam (proc, ids::bandParamId (b, ids::kFreq), 1000.0f + 700.0f * std::sin (phase));
            setParam (proc, ids::bandParamId (b, ids::kGain), 8.0f * std::sin (1.7f * phase));
        }
        const auto t0 = std::chrono::steady_clock::now();
        proc.processBlock (buffer, midi);
        seconds += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    }
    const double fraction = seconds / 10.0;
    std::printf ("plugin_rt_safety: tick cost real-time fraction = %.5f (%.3f s for 10 s of audio)\n", fraction, seconds);
    REQUIRE (fraction < 0.25);
}
