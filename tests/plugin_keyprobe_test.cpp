// KeyProbe: what the host routes into the sidechain, published with atomics for a message-thread log.

#include "plugin_test_helpers.h"

#include "plugin/KeyProbe.h"

#include <catch2/catch_test_macros.hpp>

#include <CoreFoundation/CoreFoundation.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <thread>
#include <memory>
#include <string>
#include <thread>

namespace {

using namespace sdeq::test;
using sdeq::KeyState;
namespace ids = sdeq::params;

constexpr int kN = 64;
using Buf = std::array<float, kN>;

Buf ramp (float scale)
{
    Buf b {};
    for (int i = 0; i < kN; ++i)
        b[static_cast<std::size_t> (i)] = scale * static_cast<float> (i + 1);
    return b;
}

Planar planar (int channels, int n, float scale)
{
    Planar p;
    for (int c = 0; c < channels; ++c)
    {
        std::vector<float> ch (static_cast<std::size_t> (n));
        for (int i = 0; i < n; ++i)
            ch[static_cast<std::size_t> (i)] = scale * static_cast<float> ((i % 50) + 1 + c);
        p.push_back (ch);
    }
    return p;
}

} // namespace

TEST_CASE ("plugin_keyprobe: no key is absent")
{
    const Buf m = ramp (0.01f);
    const float* main[] { m.data(), m.data() };
    REQUIRE (sdeq::classifyKey (nullptr, 2, main, 2, kN) == KeyState::Absent);
    REQUIRE (sdeq::classifyKey (main, 0, main, 2, kN) == KeyState::Absent);
}

TEST_CASE ("plugin_keyprobe: an all-zero key is silent, also when the main signal is silent")
{
    const Buf m = ramp (0.01f), z {};
    const float* main[] { m.data(), m.data() };
    const float* zero[] { z.data(), z.data() };
    REQUIRE (sdeq::classifyKey (zero, 2, main, 2, kN) == KeyState::Silent);
    REQUIRE (sdeq::classifyKey (zero, 2, zero, 2, kN) == KeyState::Silent);
}

TEST_CASE ("plugin_keyprobe: a copy of main is identicalToMain and one changed sample makes it distinct")
{
    const Buf l = ramp (0.01f), r = ramp (0.02f);
    Buf k0 = l, k1 = r;
    const float* main[] { l.data(), r.data() };
    const float* key[] { k0.data(), k1.data() };
    REQUIRE (sdeq::classifyKey (key, 2, main, 2, kN) == KeyState::IdenticalToMain);
    REQUIRE (sdeq::classifyKey (key, 1, main, 2, kN) == KeyState::IdenticalToMain);  // mono key
    k1[kN - 1] += 0.5f;
    REQUIRE (sdeq::classifyKey (key, 2, main, 2, kN) == KeyState::Distinct);
    REQUIRE (sdeq::classifyKey (key, 1, main, 2, kN) == KeyState::IdenticalToMain);  // channel 0 still equal
    k0[0] += 0.5f;
    REQUIRE (sdeq::classifyKey (key, 1, main, 2, kN) == KeyState::Distinct);
}

TEST_CASE ("plugin_keyprobe: the processor publishes layout, state and block count")
{
    PluginFixture fx;
    {
        SidechainEQAudioProcessor proc;
        setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled());
        prepareProcessor (proc, 48000.0, 480);
        processInBlocks (proc, planar (2, 4800, 0.005f), 480);
        const auto s = proc.keyProbe().snapshot();
        REQUIRE (s.state == KeyState::Absent);
        REQUIRE (s.busEnabled == 0);
        REQUIRE (s.keyCh == 0);
        REQUIRE (s.mainCh == 2);
        REQUIRE (s.blocks == 10);
    }
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
    prepareProcessor (proc, 48000.0, 480);
    Planar in = planar (2, 4800, 0.005f);
    for (const auto& ch : planar (2, 4800, 0.001f))
        in.push_back (ch);
    processInBlocks (proc, in, 480);
    const auto s = proc.keyProbe().snapshot();
    REQUIRE (s.state == KeyState::Distinct);
    REQUIRE (s.busEnabled == 1);
    REQUIRE (s.keyCh == 2);
    REQUIRE (s.mainCh == 2);
    REQUIRE (s.bypassedBlocks == 0);
}

TEST_CASE ("plugin_keyprobe: the key is compared with the main input, not the processed output")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
    prepareProcessor (proc, 48000.0, 480);
    setParam (proc, ids::toJuceString (ids::kOutputGain), 6.0f);
    Planar in = planar (2, 4800, 0.005f);
    in.push_back (in[0]);
    in.push_back (in[1]);
    processInBlocks (proc, in, 480);
    REQUIRE (proc.keyProbe().snapshot().state == KeyState::IdenticalToMain);
}

TEST_CASE ("plugin_keyprobe: a silent key says whether the track was silent too")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
    prepareProcessor (proc, 48000.0, 480);
    const Planar silence (4, std::vector<float> (480, 0.0f));
    Planar in = silence;
    in[1][479] = 0.001f;  // one sample, on the right, at the very end
    processInBlocks (proc, in, 480);
    REQUIRE (proc.keyProbe().snapshot().state == KeyState::Silent);
    REQUIRE_FALSE (proc.keyProbe().snapshot().mainSilent);
    processInBlocks (proc, silence, 480);
    REQUIRE (proc.keyProbe().snapshot().state == KeyState::Silent);
    REQUIRE (proc.keyProbe().snapshot().mainSilent);
}

TEST_CASE ("plugin_keyprobe: bypassed blocks are counted")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled());
    prepareProcessor (proc, 48000.0, 480);
    processInBlocks (proc, planar (2, 960, 0.005f), 480);
    setParam (proc, ids::toJuceString (ids::kBypass), 1.0f);
    processInBlocks (proc, planar (2, 1440, 0.005f), 480);
    const auto s = proc.keyProbe().snapshot();
    REQUIRE (s.blocks == 5);
    REQUIRE (s.bypassedBlocks == 3);
}

TEST_CASE ("plugin_keyprobe: the log line format")
{
    sdeq::KeyProbe::Snapshot s;
    s.busEnabled = 1;
    s.keyCh = 2;
    s.mainCh = 2;
    s.state = KeyState::Distinct;
    s.blocks = 123;
    s.bypassedBlocks = 4;
    s.gaps = 2;
    s.lastGapMs = 1500;
    s.resets = 3;
    REQUIRE (sdeq::formatProbe (s)
             == "SDEQ key bus=1 keyCh=2 mainCh=2 state=distinct blocks=123 bypassedBlocks=4 gaps=2 lastGapMs=1500 resets=3");
    REQUIRE (std::string (sdeq::toString (KeyState::Absent)) == "absent");
    REQUIRE (std::string (sdeq::toString (KeyState::Silent)) == "silent");
    REQUIRE (std::string (sdeq::toString (KeyState::IdenticalToMain)) == "identicalToMain");
}

// A crash cannot be forced deterministically (it needs the timer to fire inside the
// destructor), so this tests the contract that prevents it: destroying the processor off the
// message thread keeps the probe alive for the logger until the logger is destroyed on the
// message thread.
TEST_CASE ("plugin_keyprobe: off-thread destruction defers the logger to the message thread")
{
    PluginFixture fx;
    std::unique_ptr<juce::AudioProcessor> proc (createPluginFilter());
    auto* eq = dynamic_cast<SidechainEQAudioProcessor*> (proc.get());
    REQUIRE (eq != nullptr);
    setLayout (*eq, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
    prepareProcessor (*eq, 48000.0, 64);
    (void) processInBlocks (*eq, Planar (4, std::vector<float> (64, 0.25f)), 64);

    std::weak_ptr<const sdeq::KeyProbe> probe = eq->keyProbeHandle();
    REQUIRE_FALSE (probe.expired());
    CHECK (probe.use_count() >= 2); // processor + logger

    std::thread ([p = std::move (proc)]() mutable { p.reset(); }).join();

    CHECK (probe.use_count() == 1); // the logger still owns it, pending on the message thread
    CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.5, false);
    CHECK (probe.expired());
}

TEST_CASE ("plugin_keyprobe: a pause between blocks longer than the threshold counts as a render gap")
{
    sdeq::KeyProbe probe;
    constexpr std::int64_t ms = 1'000'000;
    probe.noteBlockTime (1000 * ms, 50 * ms);   // first block: nothing to compare with
    probe.noteBlockTime (1010 * ms, 50 * ms);   // normal spacing
    REQUIRE (probe.snapshot().gaps == 0);
    probe.noteBlockTime (2510 * ms, 50 * ms);   // 1.5 s without a call (Logic's bypass)
    auto s = probe.snapshot();
    REQUIRE (s.gaps == 1);
    REQUIRE (s.lastGapMs == 1500);
    probe.noteBlockTime (2520 * ms, 50 * ms);
    REQUIRE (probe.snapshot().gaps == 1);
}

TEST_CASE ("plugin_keyprobe: the processor counts resets and real render gaps")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled());
    prepareProcessor (proc, 48000.0, 480);
    processInBlocks (proc, planar (2, 960, 0.005f), 480);
    REQUIRE (proc.keyProbe().snapshot().gaps == 0);
    std::this_thread::sleep_for (std::chrono::milliseconds (300));
    processInBlocks (proc, planar (2, 960, 0.005f), 480);
    const auto s = proc.keyProbe().snapshot();
    REQUIRE (s.gaps == 1);
    REQUIRE (s.lastGapMs >= 250);
    proc.reset();
    proc.reset();
    REQUIRE (proc.keyProbe().snapshot().resets == 2);
}

TEST_CASE ("plugin_keyprobe: a new gap or reset changes the routing snapshot so it is logged at once")
{
    sdeq::KeyProbe::Snapshot a, b;
    b.gaps = 1;
    REQUIRE_FALSE (a.sameRouting (b));
    b = a;
    b.resets = 1;
    REQUIRE_FALSE (a.sameRouting (b));
}
