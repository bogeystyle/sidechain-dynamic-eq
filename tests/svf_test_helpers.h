#pragma once

// Measurement helpers that drive the library under test; the reference they are compared
// against lives in dsp_test_utils.h.

#include "dsp/Svf.h"
#include "dsp_test_utils.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

namespace sdeq::test {

// Impulse response of the double path: tick from a zero state, 1.0 then zeros.
inline std::vector<double> impulseResponseDouble (const sdeq::dsp::SvfCoeffs& c, std::size_t n)
{
    std::vector<double> h (n);
    sdeq::dsp::SvfState s;

    for (std::size_t i = 0; i < n; ++i)
        h[i] = sdeq::dsp::tick (c, s, i == 0 ? 1.0 : 0.0);
    return h;
}

// Impulse response of the shipping float path: process() on a float buffer, in chunks.
inline std::vector<double> impulseResponseFloat (const sdeq::dsp::SvfCoeffs& c, std::size_t n)
{
    std::vector<float> buf (n, 0.0f);
    if (n > 0)
        buf[0] = 1.0f;

    sdeq::dsp::SvfState s;
    constexpr std::size_t chunk = 4096;
    for (std::size_t pos = 0; pos < n; pos += chunk)
        sdeq::dsp::process (c, s, buf.data() + pos, static_cast<int> (std::min (chunk, n - pos)));

    return std::vector<double> (buf.begin(), buf.end());
}

inline CookbookType toCookbookType (sdeq::dsp::FilterType type)
{
    switch (type)
    {
        case sdeq::dsp::FilterType::Bell:      return CookbookType::Peaking;
        case sdeq::dsp::FilterType::LowShelf:  return CookbookType::LowShelf;
        case sdeq::dsp::FilterType::HighShelf: return CookbookType::HighShelf;
        case sdeq::dsp::FilterType::BandPass:  return CookbookType::BandPass0dB;
    }
    return CookbookType::Peaking;
}

// 24 log-spaced probes from 20 Hz to min(20 kHz, 0.49 fs), plus fc/2, fc and 2 fc when
// they fall inside that range (probes outside it are dropped, not clamped).
inline std::vector<double> probeFreqs (double fs, double fc)
{
    const double hi = std::min (20000.0, 0.49 * fs);
    std::vector<double> f = logSpacedFreqs (20.0, hi, 24);

    for (const double extra : { fc / 2.0, fc, 2.0 * fc })
        if (extra >= 20.0 && extra <= hi)
            f.push_back (extra);
    return f;
}

inline const char* typeName (sdeq::dsp::FilterType type)
{
    switch (type)
    {
        case sdeq::dsp::FilterType::Bell:      return "Bell";
        case sdeq::dsp::FilterType::LowShelf:  return "LowShelf";
        case sdeq::dsp::FilterType::HighShelf: return "HighShelf";
        case sdeq::dsp::FilterType::BandPass:  return "BandPass";
    }
    return "?";
}

// Config label for CAPTURE and WorstError::where.
inline std::string describe (sdeq::dsp::FilterType type, double fs, double fc, double q, double gainDb)
{
    char buf[128];
    std::snprintf (buf, sizeof (buf), "%s fs=%g fc=%g Q=%g gain=%g", typeName (type), fs, fc, q, gainDb);
    return buf;
}

} // namespace sdeq::test
