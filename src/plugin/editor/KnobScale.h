#pragma once
// Logarithmic travel for editor knobs and the curve's frequency axis: equal turns multiply the value
// by equal amounts. UI only. Host automation keeps the frozen parameter ranges and skews.

#include <algorithm>
#include <cmath>

namespace sdeq::ui {

struct KnobScale
{
    double lo;
    double hi;
    double offset { 0.0 };  // above 0 lets the range start at 0; the travel is logarithmic well above it

    double toValue (double proportion) const noexcept
    {
        const double p = std::clamp (proportion, 0.0, 1.0);
        return std::clamp ((lo + offset) * std::pow ((hi + offset) / (lo + offset), p) - offset, lo, hi);
    }

    double toProportion (double value) const noexcept
    {
        const double v = std::clamp (value, lo, hi);
        return std::clamp (std::log ((v + offset) / (lo + offset)) / std::log ((hi + offset) / (lo + offset)), 0.0, 1.0);
    }
};

// 20 Hz to 20 kHz: the curve's x axis and the frequency knobs share it.
inline constexpr KnobScale kFrequencyScale { 20.0, 20000.0 };

} // namespace sdeq::ui
