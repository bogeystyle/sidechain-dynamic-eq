#pragma once

#include <algorithm>
#include <cmath>

namespace sdeq {

// What the plugin plays: its normal output, what one band's detector hears, or only what the EQ
// changes (input minus processed).
enum class ListenTarget : int { Off = 0, Band1 = 1, Band2 = 2, Band3 = 3, Band4 = 4, Delta = 5 };

// The engine band to tap for a target, -1 for none.
inline constexpr int tapBandFor (ListenTarget target) noexcept
{
    return target >= ListenTarget::Band1 && target <= ListenTarget::Band4 ? static_cast<int> (target) - 1 : -1;
}

// Switches between sources without a click: 5 ms down to zero, swap, 5 ms back up. The source can
// only change in tick(), at zero gain, so the engine sees a new source at a control tick. A settled
// stage has a gain of exactly 1. JUCE-free, no allocation.
class ListenStage
{
public:
    void prepare (double sampleRate) noexcept
    {
        rampSamples_ = std::max (1, static_cast<int> (std::lround (kRampSeconds * sampleRate)));
        position_ = rampSamples_;
    }

    // Once per control tick, before the tick's samples.
    void tick (ListenTarget request) noexcept
    {
        if (request != source_ && position_ == 0)
            source_ = request;
        rising_ = request == source_;
    }

    // Applies the request at full gain, for the first tick after prepareToPlay.
    void snap (ListenTarget request) noexcept
    {
        source_ = request;
        position_ = rampSamples_;
        rising_ = true;
    }

    // Once per sample: the gain for that sample.
    double step() noexcept
    {
        position_ = rising_ ? std::min (position_ + 1, rampSamples_) : std::max (position_ - 1, 0);
        return gain();
    }

    double gain() const noexcept { return static_cast<double> (position_) / rampSamples_; }
    ListenTarget source() const noexcept { return source_; }

private:
    static constexpr double kRampSeconds = 0.005;

    int rampSamples_ { 1 };
    int position_ { 1 };  // 0 = silent, rampSamples_ = full gain
    bool rising_ { true };
    ListenTarget source_ { ListenTarget::Off };
};

} // namespace sdeq
