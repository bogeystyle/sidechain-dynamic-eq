#pragma once

// Test signals and measurements shared by the Listen and Delta tests.

#include "plugin_test_helpers.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace sdeq::test {

inline Planar noise (int channels, unsigned seed, int length)
{
    Planar out (static_cast<std::size_t> (channels), std::vector<float> (static_cast<std::size_t> (length)));
    for (auto& ch : out)
        for (auto& s : ch)
        {
            seed = seed * 1664525u + 1013904223u;
            s = 0.5f * (static_cast<float> (seed >> 8) / 8388608.0f - 1.0f);
        }
    return out;
}

inline std::vector<float> cosine (double hz, float amp, double sampleRate, int length)
{
    std::vector<float> out (static_cast<std::size_t> (length));
    for (int i = 0; i < length; ++i)
        out[static_cast<std::size_t> (i)] = amp * static_cast<float> (std::cos (2.0 * std::numbers::pi * hz * i / sampleRate));
    return out;
}

// Main channels first, key channels after: the host's channel order.
inline Planar join (Planar main, const Planar& key)
{
    main.insert (main.end(), key.begin(), key.end());
    return main;
}

inline Planar slice (const Planar& p, int from, int to)
{
    Planar r;
    for (const auto& ch : p)
        r.emplace_back (ch.begin() + from, ch.begin() + to);
    return r;
}

inline void append (Planar& dst, const Planar& src)
{
    if (dst.empty())
        dst.resize (src.size());
    for (std::size_t c = 0; c < dst.size(); ++c)
        dst[c].insert (dst[c].end(), src[c].begin(), src[c].end());
}

inline float peak (const std::vector<float>& x)
{
    float m = 0.0f;
    for (const float s : x)
        m = std::max (m, std::abs (s));
    return m;
}

inline float largestStep (const std::vector<float>& x)
{
    float m = 0.0f;
    for (std::size_t i = 1; i < x.size(); ++i)
        m = std::max (m, std::abs (x[i] - x[i - 1]));
    return m;
}

} // namespace sdeq::test
