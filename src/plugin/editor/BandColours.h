#pragma once

#include <array>
#include <cstddef>

#include <juce_graphics/juce_graphics.h>

namespace sdeq::ui {

// One colour per band, shared by the curve's markers, the band cards and the panels.
inline juce::Colour bandColour (std::size_t band)
{
    static const std::array<juce::Colour, 4> colours { juce::Colour (0xffef5350), juce::Colour (0xffffb74d),
                                                       juce::Colour (0xff81c784), juce::Colour (0xffba68c8) };
    return colours[band % colours.size()];
}

// The curve, and the Delta button that plays what it does.
inline juce::Colour curveColour() { return juce::Colour (0xff4fc3f7); }

// Something needs attention. Always next to words that say what.
inline juce::Colour warningColour() { return juce::Colour (0xffffca28); }

} // namespace sdeq::ui
