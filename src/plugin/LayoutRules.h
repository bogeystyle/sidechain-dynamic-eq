#pragma once

namespace sdeq {

// The sidechain width is deliberately independent of the main width: JUCE's AU wrapper
// probes main widths with the sidechain held at its current layout, so coupling them drops mono.
constexpr bool isSupportedLayout(int mainIn, int mainOut, int sidechain) noexcept
{
    return mainIn == mainOut && (mainIn == 1 || mainIn == 2)
        && (sidechain == 0 || sidechain == 1 || sidechain == 2);
}

} // namespace sdeq
