#pragma once
// Where frequencies and gains lie on the curve graph. Drawing and dragging both use it, so a point
// always follows the pointer. Framework-free.

#include <algorithm>

#include "plugin/CurveModel.h"
#include "plugin/editor/KnobScale.h"

namespace sdeq {

struct CurveGeometry
{
    static constexpr double kRangeDb = 30.0;    // the graph, either way
    static constexpr double kMaxGainDb = 24.0;  // the Gain parameter, either way

    double left, top, width, height;

    double xOf (double hz) const noexcept { return left + width * ui::kFrequencyScale.toProportion (hz); }
    double yOf (double db) const noexcept { return top + height * (kRangeDb - db) / (2.0 * kRangeDb); }

    struct Position
    {
        double x, y;
    };
    Position pointOf (const CurveBand& band) const noexcept { return { xOf (band.freqHz), yOf (markerDb (band)) }; }

    // The band setting that puts its point at a position, or as near as its limits allow.
    struct Setting
    {
        double freqHz, gainDb;
    };
    Setting settingAt (dsp::FilterType type, double x, double y) const noexcept
    {
        const double db = kRangeDb - 2.0 * kRangeDb * (y - top) / height;
        const double dbPerGainDb = markerDb ({ true, type, 1000.0, 1.0, 1.0 });
        return { ui::kFrequencyScale.toValue ((x - left) / width), std::clamp (db / dbPerGainDb, -kMaxGainDb, kMaxGainDb) };
    }
};

} // namespace sdeq
