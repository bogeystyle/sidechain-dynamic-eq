#pragma once

#include <cmath>

namespace sdeq {

namespace detail {
// Non-finite key samples contribute silence so NaN/Inf cannot reach the output.
inline float finiteOrZero (float x) noexcept { return std::isfinite (x) ? x : 0.0f; }
} // namespace detail

// Values match the indices of the "Monitor" choice parameter.
enum class MonitorMode : int { Main = 0, Sidechain = 1, MainPlusSidechain = 2 };

// Routes the sidechain into the main buffer in place, for the Monitor probe.
// - Main: main is untouched.
// - Sidechain: main is replaced by the sidechain; MainPlusSidechain: the sidechain is added.
// - A mono sidechain feeds every main channel; a stereo sidechain into a mono main is
//   averaged so the key is not reduced to its left channel.
// - Non-finite key samples count as 0.
// - No sidechain (null or zero channels): Sidechain mode silences main, the others leave it.
inline void applyMonitor (MonitorMode mode, float* const* main, int numMain,
                          const float* const* sidechain, int numSidechain, int numSamples) noexcept
{
    if (mode == MonitorMode::Main || numSamples <= 0)
        return;

    const bool replace = mode == MonitorMode::Sidechain;
    const bool hasSidechain = sidechain != nullptr && numSidechain > 0;

    for (int c = 0; c < numMain; ++c)
    {
        float* out = main[c];

        if (! hasSidechain)
        {
            if (replace)
                for (int i = 0; i < numSamples; ++i)
                    out[i] = 0.0f;
            continue;
        }

        if (numMain == 1 && numSidechain >= 2)
        {
            for (int i = 0; i < numSamples; ++i)
            {
                const float s = 0.5f * (detail::finiteOrZero (sidechain[0][i]) + detail::finiteOrZero (sidechain[1][i]));
                out[i] = replace ? s : out[i] + s;
            }
            continue;
        }

        const float* in = sidechain[c < numSidechain ? c : numSidechain - 1];
        for (int i = 0; i < numSamples; ++i)
            {
            const float k = detail::finiteOrZero (in[i]);
            out[i] = replace ? k : out[i] + k;
        }
    }
}

} // namespace sdeq
