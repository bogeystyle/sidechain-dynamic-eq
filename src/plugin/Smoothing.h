#pragma once

#include <algorithm>
#include <cmath>
#include <functional>

namespace sdeq {

// One-pole smoother stepped once per control tick (JUCE-free, no allocation).
// Linear mode smooths the value itself; Log mode smooths log(value), so a frequency or Q moves
// geometrically and never overshoots. When the smoothed value is within 1e-9 (relative to
// max(1, |target|), measured in the smoothing domain) of the target it snaps to it, and value()
// then returns the plain stored target, so a settled smoother equals the raw parameter exactly.
class ControlSmoother
{
public:
    enum class Mode { Linear, Log };

    void prepare (double sampleRate, int samplesPerTick, double tauSeconds, Mode mode) noexcept
    {
        mode_ = mode;
        coeff_ = 1.0 - std::exp (-static_cast<double> (samplesPerTick) / (sampleRate * tauSeconds));
    }

    // Jump to the value with no ramp.
    void reset (double value) noexcept
    {
        if (! acceptable (value))
            return;
        target_ = value;
        current_ = toDomain (value);
        snapped_ = true;
    }

    // Non-finite targets (and non-positive ones in Log mode) are ignored.
    void setTarget (double target) noexcept
    {
        if (! acceptable (target) || std::equal_to<double> {} (target, target_))
            return;
        target_ = target;
        snapped_ = false;
    }

    double step() noexcept
    {
        if (! snapped_)
        {
            const double goal = toDomain (target_);
            if (std::abs (goal - current_) < 1e-9 * std::max (1.0, std::abs (goal)))
            {
                current_ = goal;
                snapped_ = true;
            }
            else
            {
                current_ += coeff_ * (goal - current_);
            }
        }
        return value();
    }

    double value() const noexcept { return snapped_ ? target_ : fromDomain (current_); }
    bool settled() const noexcept { return snapped_; }

private:
    bool acceptable (double v) const noexcept { return std::isfinite (v) && (mode_ == Mode::Linear || v > 0.0); }
    double toDomain (double v) const noexcept { return mode_ == Mode::Log ? std::log (v) : v; }
    double fromDomain (double d) const noexcept { return mode_ == Mode::Log ? std::exp (d) : d; }

    Mode mode_ = Mode::Linear;
    double coeff_ = 1.0;
    double target_ = 0.0;
    double current_ = 0.0;
    bool snapped_ = true;
};

} // namespace sdeq
