#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace sdeq::ui {

// Pressing a control never writes a value. Moving 3 px from the press does.
inline bool isDrag (const juce::MouseEvent& e) noexcept
{
    return e.position.getDistanceFrom (e.mouseDownPosition) >= 3.0f;
}

} // namespace sdeq::ui
