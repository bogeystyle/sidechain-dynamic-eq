// The sample feeds to the editor: order, overflow, and a real reader running against a real writer.

#include "plugin_signals.h"

#include <algorithm>
#include <atomic>
#include <limits>
#include <thread>

#include "plugin/SampleFifo.h"
#include "plugin/UiBus.h"

namespace {

using namespace sdeq::test;
using sdeq::SampleFifo;
namespace ids = sdeq::params;

const auto kStereo = juce::AudioChannelSet::stereo();

// Pushes the numbers from, from + 1, ... as one mono block.
void pushCounting (SampleFifo& fifo, int from, int count)
{
    std::vector<float> block (static_cast<std::size_t> (count));
    for (int i = 0; i < count; ++i)
        block[static_cast<std::size_t> (i)] = static_cast<float> (from + i);
    const float* channels[] { block.data() };
    fifo.push (channels, 1, count);
}

std::vector<float> pullAll (SampleFifo& fifo)
{
    std::vector<float> out (static_cast<std::size_t> (fifo.available()));
    REQUIRE (fifo.pull (out.data(), static_cast<int> (out.size())) == static_cast<int> (out.size()));
    return out;
}

std::vector<float> average (const std::vector<float>& l, const std::vector<float>& r)
{
    std::vector<float> out (l.size());
    for (std::size_t i = 0; i < l.size(); ++i)
        out[i] = 0.5f * (l[i] + r[i]);
    return out;
}

} // namespace

TEST_CASE ("plugin_ui_bus: samples stay in order across many wrap-arounds")
{
    SampleFifo fifo (100);
    int pushed = 0, read = 0;
    std::vector<float> buffer (64);
    for (int round = 0; round < 500; ++round)
    {
        const int count = 1 + round * 7 % 37;
        pushCounting (fifo, pushed, count);
        pushed += count;
        while (fifo.available() > 40)
        {
            const int got = fifo.pull (buffer.data(), 1 + round * 5 % 64);
            REQUIRE (got > 0);
            for (int i = 0; i < got; ++i)
                REQUIRE (buffer[static_cast<std::size_t> (i)] == static_cast<float> (read + i));
            read += got;
        }
    }
    REQUIRE (read > 5000);
    REQUIRE (fifo.dropped() == 0);
}

TEST_CASE ("plugin_ui_bus: a full feed keeps the oldest samples and counts the rest")
{
    SampleFifo fifo (100);
    pushCounting (fifo, 0, 70);
    pushCounting (fifo, 70, 70);
    REQUIRE (fifo.available() == 100);
    REQUIRE (fifo.dropped() == 40);
    const auto kept = pullAll (fifo);
    for (int i = 0; i < 100; ++i)
        REQUIRE (kept[static_cast<std::size_t> (i)] == static_cast<float> (i));

    float unused = 7.0f;
    REQUIRE (fifo.pull (&unused, 1) == 0);
    REQUIRE (unused == 7.0f);

    pushCounting (fifo, 0, 30);
    fifo.discardAll();
    REQUIRE (fifo.available() == 0);
    pushCounting (fifo, 500, 1);
    REQUIRE (pullAll (fifo) == std::vector<float> { 500.0f });
}

TEST_CASE ("plugin_ui_bus: stereo is averaged and bad samples become zero")
{
    SampleFifo fifo (100);
    const std::vector<float> l { 1.0f, std::numeric_limits<float>::quiet_NaN(), 0.5f };
    const std::vector<float> r { 0.0f, 1.0f, std::numeric_limits<float>::infinity() };
    const float* channels[] { l.data(), r.data() };
    fifo.push (channels, 2, 3);
    REQUIRE (pullAll (fifo) == std::vector<float> { 0.5f, 0.0f, 0.0f });
}

TEST_CASE ("plugin_ui_bus: a reader and a writer on two threads lose nothing uncounted")
{
    SampleFifo fifo (4096);
    constexpr int kTotal = 4'000'000;  // below 2^24, so every number is exact as a float
    std::atomic<bool> done { false };
    std::thread writer ([&]
    {
        for (int pushed = 0, round = 0; pushed < kTotal; ++round)
        {
            const int count = std::min (1 + round * 31 % 700, kTotal - pushed);
            pushCounting (fifo, pushed, count);
            pushed += count;
        }
        done = true;
    });

    std::vector<float> buffer (1000);
    std::uint64_t read = 0;
    float last = -1.0f;
    bool increasing = true;
    for (int round = 0;; ++round)
    {
        const bool finished = done;  // read before pulling, so nothing pushed earlier is missed
        const int got = fifo.pull (buffer.data(), 1 + round * 17 % 1000);
        for (int i = 0; i < got; ++i)
        {
            increasing = increasing && buffer[static_cast<std::size_t> (i)] > last;
            last = buffer[static_cast<std::size_t> (i)];
        }
        read += static_cast<std::uint64_t> (got);
        if (finished && fifo.available() == 0)
            break;
    }
    writer.join();
    REQUIRE (increasing);
    REQUIRE (read > 0);
    REQUIRE (read + fifo.dropped() == static_cast<std::uint64_t> (kTotal));
}

TEST_CASE ("plugin_ui_bus: the processor feeds input, output and sidechain only to an attached reader")
{
    PluginFixture fx;
    SidechainEQAudioProcessor p;
    setLayout (p, kStereo, kStereo);
    setParam (p, ids::bandParamId (0, ids::kOn), 1.0f);
    setParam (p, ids::bandParamId (0, ids::kGain), 6.0f);
    setParam (p, ids::toJuceString (ids::kOutputGain), -3.0f);
    prepareProcessor (p, 48000.0, 480);
    const auto audio = join (noise (2, 41u, 4800), noise (2, 42u, 4800));
    auto& bus = p.uiBus();

    processInBlocks (p, audio, 480);
    REQUIRE (bus.input.available() == 0);
    REQUIRE (bus.output.available() == 0);
    REQUIRE (bus.sidechain.available() == 0);

    bus.setReaderActive (true);
    const auto out = processInBlocks (p, audio, 480);
    REQUIRE (pullAll (bus.input) == average (audio[0], audio[1]));
    REQUIRE (pullAll (bus.output) == average (out[0], out[1]));
    REQUIRE (pullAll (bus.sidechain) == average (audio[2], audio[3]));

    // What was left over from an earlier reader is dropped when a new one attaches.
    processInBlocks (p, audio, 480);
    bus.setReaderActive (false);
    processInBlocks (p, audio, 480);
    REQUIRE (bus.input.available() == 4800);
    bus.setReaderActive (true);
    REQUIRE (bus.input.available() == 0);
    REQUIRE (bus.output.available() == 0);
    REQUIRE (bus.sidechain.available() == 0);
}

TEST_CASE ("plugin_ui_bus: reading while the audio thread runs")
{
    PluginFixture fx;
    SidechainEQAudioProcessor p;
    setLayout (p, kStereo, kStereo);
    setParam (p, ids::bandParamId (0, ids::kOn), 1.0f);
    setParam (p, ids::bandParamId (0, ids::kThresh), -60.0f);
    prepareProcessor (p, 48000.0, 64);
    auto& bus = p.uiBus();
    bus.setReaderActive (true);

    constexpr int kBlocks = 5000;
    std::atomic<bool> done { false };
    std::thread audioThread ([&]
    {
        auto block = join (noise (2, 43u, 64), noise (2, 44u, 64));
        for (int i = 0; i < kBlocks; ++i)
        {
            std::vector<float*> ptrs { block[0].data(), block[1].data(), block[2].data(), block[3].data() };
            juce::AudioBuffer<float> buffer (ptrs.data(), 4, 64);
            juce::MidiBuffer midi;
            p.processBlock (buffer, midi);
        }
        done = true;
    });

    std::vector<float> buffer (2048);
    std::uint64_t read = 0;
    float highest = 0.0f;
    for (;;)
    {
        const bool finished = done;
        for (const auto& band : bus.takeMeters().bands)
            highest = std::max (highest, band.reductionDb);
        read += static_cast<std::uint64_t> (bus.input.pull (buffer.data(), 2048));
        bus.output.pull (buffer.data(), 2048);
        bus.sidechain.pull (buffer.data(), 2048);
        if (finished && bus.input.available() == 0)
            break;
    }
    audioThread.join();
    REQUIRE (bus.takeMeters().blocks == static_cast<std::uint64_t> (kBlocks));
    REQUIRE (highest > 0.0f);
    REQUIRE (read + bus.input.dropped() == static_cast<std::uint64_t> (kBlocks) * 64u);
}
