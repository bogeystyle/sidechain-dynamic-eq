#pragma once
// Puts unit-aware text on a slider. Call it after creating the slider's parameter attachment,
// which installs its own text functions.

#include <cmath>

#include <juce_gui_basics/juce_gui_basics.h>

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

} // namespace sdeq::ui
