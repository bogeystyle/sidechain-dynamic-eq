#pragma once

// JUCE-free model of the editor's EQ curve: the sum of every enabled band's response, designed
// with the same makeCoeffs the audio path uses.

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>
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

// The enabled bands' filters, designed once and evaluated at as many frequencies as needed.
// A non-positive or non-finite sample rate counts as 48 kHz (the editor can open before prepareToPlay).
class CurveFilters
{
public:
    CurveFilters (const std::array<CurveBand, 4>& bands, double sampleRate) noexcept
        : sampleRate_ (std::isfinite (sampleRate) && sampleRate > 0.0 ? sampleRate : 48000.0)
    {
        for (const auto& b : bands)
            if (b.on)
                coeffs_[count_++] = sdeq::dsp::makeCoeffs (b.type, sampleRate_, b.freqHz, b.q, b.gainDb);
    }

    double responseDb (double freqHz) const noexcept
    {
        double total = 0.0;
        for (std::size_t i = 0; i < count_; ++i)
            total += sdeq::dsp::EqResponse::magnitudeDb (coeffs_[i], sampleRate_, freqHz);
        return total;
    }

    // Calls f with frequencies packed around the places where a sharp filter bends fastest: its poles
    // and its zeros, where Dr and Nr in EqResponse.h pass through zero. Distances are in units of the
    // bandwidth there and grow by a fifth per step, so the gaps suit any Q, gain and frequency.
    template <typename F>
    void forEachDetail (F&& f) const
    {
        for (std::size_t i = 0; i < count_; ++i)
        {
            const auto& c = coeffs_[i];
            const double zero = std::sqrt ((c.m0 + c.m2) / c.m0);
            const double zeroWidth = (c.k + c.m1 / c.m0) / zero;
            for (const auto& [centre, width] : { std::pair { 1.0, c.k }, std::pair { zero, zeroWidth } })
            {
                const auto emit = [&, x = centre, w = width] (double bandwidths)
                { f (sampleRate_ / std::numbers::pi * std::atan (c.g * x * std::exp (w * bandwidths))); };
                emit (0.0);
                for (double t = 0.12; t < 100.0; t = std::max (t + 0.12, t * 1.2))
                {
                    emit (t);
                    emit (-t);
                }
            }
        }
    }

private:
    double sampleRate_;
    std::array<sdeq::dsp::SvfCoeffs, 4> coeffs_ {};
    std::size_t count_ { 0 };
};

inline double combinedResponseDb (const std::array<CurveBand, 4>& bands, double sampleRate, double freqHz) noexcept
{
    return CurveFilters (bands, sampleRate).responseDb (freqHz);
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

// The bands as they are while ducking: the engine subtracts each cut from its band's gain and runs
// the same filter, so the live curve is exact.
inline std::array<CurveBand, 4> withReductions (std::array<CurveBand, 4> bands, const std::array<double, 4>& cutsDb) noexcept
{
    for (std::size_t b = 0; b < bands.size(); ++b)
        bands[b].gainDb -= cutsDb[b];
    return bands;
}

struct CurvePoint
{
    double x, db;
};

// The points to join with straight lines on a graph `width` pixels wide with the kFrequencyScale axis.
// One per pixel, plus extra ones where a filter bends fast: at Q 18 a peak is narrower than a pixel,
// and even spacing would cut its top off.
inline std::vector<CurvePoint> curvePoints (const std::array<CurveBand, 4>& bands, double sampleRate, double width)
{
    const CurveFilters filters (bands, sampleRate);

    std::vector<double> xs;
    xs.reserve (static_cast<std::size_t> (width) + 600);
    for (double x = 0.0; x < width; x += 1.0)
        xs.push_back (x);
    xs.push_back (width);
    filters.forEachDetail ([&] (double hz) { xs.push_back (width * ui::kFrequencyScale.toProportion (hz)); });
    std::sort (xs.begin(), xs.end());
    xs.erase (std::unique (xs.begin(), xs.end()), xs.end());

    std::vector<CurvePoint> points;
    points.reserve (xs.size());
    for (const double x : xs)
        points.push_back ({ x, filters.responseDb (ui::kFrequencyScale.toValue (x / width)) });
    return points;
}

} // namespace sdeq
