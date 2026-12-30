#pragma once

// JUCE-free model of the editor's static EQ curve: the sum of every enabled band's response,
// designed with the same makeCoeffs the audio path uses. Ducking is not included.

#include <array>
#include <cmath>
#include <vector>

#include "dsp/EqResponse.h"
#include "dsp/Svf.h"
#include "plugin/ParamMap.h"
#include "plugin/editor/KnobScale.h"

namespace sdeq {

struct CurveBand
{
    bool on {};
    sdeq::dsp::FilterType type { sdeq::dsp::FilterType::Bell };
    double freqHz { 1000.0 }, q { 1.0 }, gainDb { 0.0 };
};

// A non-positive or non-finite sample rate counts as 48 kHz (the editor can open before prepareToPlay).
inline double combinedResponseDb (const std::array<CurveBand, 4>& bands, double sampleRate, double freqHz) noexcept
{
    const double sr = (std::isfinite (sampleRate) && sampleRate > 0.0) ? sampleRate : 48000.0;
    double total = 0.0;
    for (const auto& b : bands)
    {
        if (! b.on)
            continue;
        const auto c = sdeq::dsp::makeCoeffs (b.type, sr, b.freqHz, b.q, b.gainDb);
        total += sdeq::dsp::EqResponse::magnitudeDb (c, sr, freqHz);
    }
    return total;
}

// Where a band's own curve passes its set frequency: full gain for a bell, half for a shelf (its corner).
inline double markerDb (const CurveBand& b) noexcept
{
    const bool shelf = b.type == sdeq::dsp::FilterType::LowShelf || b.type == sdeq::dsp::FilterType::HighShelf;
    return shelf ? 0.5 * b.gainDb : b.gainDb;
}

inline CurveBand toCurveBand (const BandParamValues& v) noexcept
{
    const auto p = toBandParams (v);
    return { p.enabled, p.type, p.freqHz, p.q, p.gainDb };
}

inline std::array<CurveBand, 4> withReductions (std::array<CurveBand, 4> bands, const std::array<double, 4>&) noexcept
{
    return bands;
}

struct CurvePoint
{
    double x, db;
};

inline std::vector<CurvePoint> curvePoints (const std::array<CurveBand, 4>& bands, double sampleRate, double width)
{
    std::vector<CurvePoint> points;
    for (double x = 0.0; x <= width; x += 2.0)
        points.push_back ({ x, combinedResponseDb (bands, sampleRate, ui::kFrequencyScale.toValue (x / width)) });
    return points;
}

} // namespace sdeq
