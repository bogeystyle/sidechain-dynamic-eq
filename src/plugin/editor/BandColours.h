#pragma once

#include <array>
#include <cstddef>

#include <juce_graphics/juce_graphics.h>

namespace sdeq::ui {

// One colour per band, shared by the curve's markers and the band strips.
inline juce::Colour bandColour (std::size_t band)
{
    static const std::array<juce::Colour, 4> colours { juce::Colour (0xffef5350), juce::Colour (0xffffb74d),
                                                       juce::Colour (0xff81c784), juce::Colour (0xffba68c8) };
    return colours[band % colours.size()];
}

} // namespace sdeq::ui
