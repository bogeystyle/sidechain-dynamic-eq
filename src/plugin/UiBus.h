#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

#include "dsp/DynamicEqEngine.h"

namespace sdeq {

// One band's meter: the level its detector hears, and how much it is cutting.
struct BandMeterValues
{
    float keyLevelDb { static_cast<float> (dsp::kLevelFloorDb) };
    float reductionDb { 0.0f };
};

using MeterValues = std::array<BandMeterValues, dsp::DynamicEqEngine::kNumBands>;

// The data feed from the audio thread to the editor.
class UiBus
{
public:
    struct MeterReading
    {
        MeterValues bands {};
        std::uint64_t blocks { 0 };  // blocks published so far; unchanged means nothing is playing
    };

    void publishMeters (const MeterValues&) noexcept {}
    MeterReading takeMeters() noexcept { return {}; }
};

} // namespace sdeq
