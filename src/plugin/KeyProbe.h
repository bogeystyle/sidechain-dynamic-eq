#pragma once

#include <atomic>
#include <memory>
#include <cstdint>
#include <string>

#include <juce_events/juce_events.h>

namespace sdeq {

// What the host put on the sidechain bus in one block, for the log and the window's status. It never
// changes the sound.
enum class KeyState : int { Absent, Silent, IdenticalToMain, Distinct };

const char* toString (KeyState state) noexcept;

// Stops at the first sample that is not zero.
inline bool isSilent (const float* const* channels, int numChannels, int numSamples) noexcept
{
    for (int c = 0; c < numChannels; ++c)
        for (int i = 0; i < numSamples; ++i)
            if (! juce::exactlyEqual (channels[c][i], 0.0f))
                return false;
    return true;
}

// Silent wins over identical (a silent key next to a silent main is Silent). Channels are compared
// pairwise, as many as both sides have. Stops at the first sample that settles the answer.
inline KeyState classifyKey (const float* const* key, int numKey, const float* const* main, int numMain,
                             int numSamples) noexcept
{
    if (key == nullptr || numKey <= 0)
        return KeyState::Absent;

    if (isSilent (key, numKey, numSamples))
        return KeyState::Silent;

    const int shared = main == nullptr ? 0 : (numKey < numMain ? numKey : numMain);
    if (shared <= 0)
        return KeyState::Distinct;
    for (int c = 0; c < shared; ++c)
        for (int i = 0; i < numSamples; ++i)
            if (! juce::exactlyEqual (key[c][i], main[c][i]))
                return KeyState::Distinct;
    return KeyState::IdenticalToMain;
}

// Written by the audio thread (relaxed stores only), read by the message thread. The fields are
// independent, so a snapshot may mix two neighbouring blocks; that is fine for a log line and for a status that waits before it changes.
struct KeyProbe
{
    struct Snapshot
    {
        KeyState state { KeyState::Absent };
        int busEnabled { 0 };
        int keyCh { 0 };
        int mainCh { 0 };
        bool mainSilent { false };  // looked at only while the key is silent
        std::uint64_t blocks { 0 };
        std::uint64_t bypassedBlocks { 0 };
        std::uint64_t gaps { 0 };       // times the host stopped calling processBlock (e.g. Logic's own bypass)
        std::int64_t lastGapMs { 0 };   // length of the most recent gap
        std::uint64_t resets { 0 };     // reset() calls (AU Reset)

        // Includes the gap and reset counters, so a new gap or reset is logged at once.
        bool sameRouting (const Snapshot& o) const noexcept
        {
            return state == o.state && busEnabled == o.busEnabled && keyCh == o.keyCh && mainCh == o.mainCh
                   && gaps == o.gaps && resets == o.resets;
        }
    };

    void publish (KeyState s, bool bus, int key, int main, bool bypassed, bool trackSilent) noexcept
    {
        state.store (static_cast<int> (s), std::memory_order_relaxed);
        busEnabled.store (bus ? 1 : 0, std::memory_order_relaxed);
        keyCh.store (key, std::memory_order_relaxed);
        mainCh.store (main, std::memory_order_relaxed);
        mainSilent.store (trackSilent, std::memory_order_relaxed);
        blocks.fetch_add (1, std::memory_order_relaxed);
        if (bypassed)
            bypassedBlocks.fetch_add (1, std::memory_order_relaxed);
    }

    // Audio thread, once per block: a pause since the previous block longer than thresholdNs is a gap.
    void noteBlockTime (std::int64_t nowNs, std::int64_t thresholdNs) noexcept
    {
        const auto previous = lastBlockNs.exchange (nowNs, std::memory_order_relaxed);
        if (previous > 0 && nowNs - previous > thresholdNs)
        {
            lastGapMs.store ((nowNs - previous) / 1'000'000, std::memory_order_relaxed);
            gaps.fetch_add (1, std::memory_order_relaxed);
        }
    }

    void noteReset() noexcept { resets.fetch_add (1, std::memory_order_relaxed); }

    Snapshot snapshot() const noexcept
    {
        Snapshot s;
        s.state = static_cast<KeyState> (state.load (std::memory_order_relaxed));
        s.busEnabled = busEnabled.load (std::memory_order_relaxed);
        s.keyCh = keyCh.load (std::memory_order_relaxed);
        s.mainCh = mainCh.load (std::memory_order_relaxed);
        s.mainSilent = mainSilent.load (std::memory_order_relaxed);
        s.blocks = blocks.load (std::memory_order_relaxed);
        s.bypassedBlocks = bypassedBlocks.load (std::memory_order_relaxed);
        s.gaps = gaps.load (std::memory_order_relaxed);
        s.lastGapMs = lastGapMs.load (std::memory_order_relaxed);
        s.resets = resets.load (std::memory_order_relaxed);
        return s;
    }

    std::atomic<int> state { 0 }, busEnabled { 0 }, keyCh { 0 }, mainCh { 0 };
    std::atomic<bool> mainSilent { false };
    std::atomic<std::uint64_t> blocks { 0 }, bypassedBlocks { 0 }, gaps { 0 }, resets { 0 };
    std::atomic<std::int64_t> lastBlockNs { 0 }, lastGapMs { 0 };
    static_assert (std::atomic<std::uint64_t>::is_always_lock_free && std::atomic<int>::is_always_lock_free && std::atomic<bool>::is_always_lock_free
                   && std::atomic<std::int64_t>::is_always_lock_free);
};

// Message thread only.
std::string formatProbe (const KeyProbe::Snapshot& snapshot);

// Message thread only. Logs when the routing changes, and every 10 s while blocks keep arriving so
// the counters are visible.
class KeyProbeLogger : private juce::Timer
{
public:
    explicit KeyProbeLogger (std::shared_ptr<const KeyProbe> probe);
    ~KeyProbeLogger() override;

private:
    void timerCallback() override;

    std::shared_ptr<const KeyProbe> probe_;
    KeyProbe::Snapshot last_;
    int ticksSinceLog_ { 0 };
};

} // namespace sdeq
