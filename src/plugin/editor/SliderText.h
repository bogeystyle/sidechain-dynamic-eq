#pragma once
// Unit-aware text and logarithmic travel for a slider. Call both after creating the slider's
// parameter attachment, which installs its own text functions and range.

#include <cmath>

#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/editor/KnobScale.h"
#include "plugin/editor/ValueFormat.h"

namespace sdeq::ui {

inline void setUnitText (juce::Slider& slider, Unit unit)
{
    slider.textFromValueFunction = [unit] (double v) { return juce::String (formatValue (unit, v)); };
    slider.valueFromTextFunction = [unit, &slider] (const juce::String& text)
    {
        const double v = parseValue (unit, text.toStdString());
        return std::isfinite (v) ? v : slider.getValue();  // unreadable text keeps the value
    };
    slider.updateText();
}

// Replaces only the knob's travel. The attachment passes plain values, so the parameter's own range
// and skew (the frozen automation contract) are not involved.
inline void setLogTravel (juce::Slider& slider, double offset = 0.0)
{
    const KnobScale scale { slider.getMinimum(), slider.getMaximum(), offset };
    slider.setNormalisableRange ({ scale.lo, scale.hi,
                                   [scale] (double, double, double p) { return scale.toValue (p); },
                                   [scale] (double, double, double v) { return scale.toProportion (v); },
                                   [] (double lo, double hi, double v) { return juce::jlimit (lo, hi, v); } });
    slider.updateText();
}

} // namespace sdeq::ui
