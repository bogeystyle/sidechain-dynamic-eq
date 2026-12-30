#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

#include "dsp/DynamicEqEngine.h"
#include "plugin/SampleFifo.h"

namespace sdeq {

// One band's meter: the level its detector hears, and how much it is cutting.
struct BandMeterValues
{
    float keyLevelDb { static_cast<float> (dsp::kLevelFloorDb) };
    float reductionDb { 0.0f };
};

using MeterValues = std::array<BandMeterValues, dsp::DynamicEqEngine::kNumBands>;

// The data feed from the audio thread to the editor. One writer, one reader, no locks: neither side
// ever waits for the other.
class UiBus
{
public:
    struct MeterReading
    {
        MeterValues bands {};
        std::uint64_t blocks { 0 };  // blocks published so far; unchanged means nothing is playing
    };

    // Audio thread, once per block. Values collect as maxima until the reader takes them, so a
    // short peak is not lost between two screen frames.
    void publishMeters (const MeterValues& values) noexcept
    {
        for (std::size_t b = 0; b < values.size(); ++b)
        {
            raise (levels_[b], values[b].keyLevelDb);
            raise (reductions_[b], values[b].reductionDb);
        }
        blocks_.fetch_add (1, std::memory_order_release);
    }

    // Message thread. Returns the maxima since the last call and starts over.
    MeterReading takeMeters() noexcept
    {
        MeterReading reading;
        reading.blocks = blocks_.load (std::memory_order_acquire);
        for (std::size_t b = 0; b < reading.bands.size(); ++b)
        {
            constexpr BandMeterValues empty;
            reading.bands[b].keyLevelDb = levels_[b].exchange (empty.keyLevelDb, std::memory_order_relaxed);
            reading.bands[b].reductionDb = reductions_[b].exchange (empty.reductionDb, std::memory_order_relaxed);
        }
        return reading;
    }

    // Message thread. The audio thread fills the sample feeds only while a reader is attached.
    // Attaching first drops whatever an earlier reader left behind.
    void setReaderActive (bool active) noexcept
    {
        if (active)
            for (auto* feed : { &input, &output, &sidechain })
                feed->discardAll();
        readerActive_.store (active, std::memory_order_relaxed);
    }
    bool readerActive() const noexcept { return readerActive_.load (std::memory_order_relaxed); }

    // For a spectrum display: the track before the EQ, what the plugin plays, and the key. The three
    // are not aligned sample for sample, because a reader can attach in the middle of a block.
    SampleFifo input, output, sidechain;

private:
    using Values = std::array<std::atomic<float>, dsp::DynamicEqEngine::kNumBands>;

    // Not one atomic step. If the reader takes the old maximum in between, at worst this block's
    // smaller value is skipped.
    static void raise (std::atomic<float>& maximum, float value) noexcept
    {
        if (value > maximum.load (std::memory_order_relaxed))
            maximum.store (value, std::memory_order_relaxed);
    }

    static Values filledWith (float v) noexcept { return { v, v, v, v }; }

    Values levels_ { filledWith (BandMeterValues {}.keyLevelDb) };
    Values reductions_ { filledWith (BandMeterValues {}.reductionDb) };
    std::atomic<std::uint64_t> blocks_ { 0 };
    std::atomic<bool> readerActive_ { false };
    static_assert (std::atomic<float>::is_always_lock_free && std::atomic<std::uint64_t>::is_always_lock_free
                   && std::atomic<bool>::is_always_lock_free);
    static_assert (dsp::DynamicEqEngine::kNumBands == 4, "filledWith lists one value per band");
};

} // namespace sdeq
