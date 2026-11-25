#pragma once

#include <cmath>

#include "dsp/Band.h"

namespace sdeq {

// One band's 13 parameter values exactly as the parameters hold them: plain (un-normalised)
// floats, where on and detFollow are 0/1 and type and key are choice indices. JUCE-free, so
// the mapping below is unit-testable. Defaults match the parameter layout's band defaults
// (freqHz is per band there: kDefaultBandFreqHz).
struct BandParamValues
{
    float on { 0.0f };
    float type { 0.0f };  // 0 Bell, 1 Low Shelf, 2 High Shelf
    float freqHz { 1000.0f };
    float q { 1.0f };
    float gainDb { 0.0f };
    float thresholdDb { -30.0f };
    float ratio { 4.0f };
    float maxCutDb { 6.0f };
    float attackMs { 10.0f };
    float releaseMs { 150.0f };
    float key { 0.0f };  // 0 Internal, 1 External
    float detFollow { 1.0f };
    float detFreqHz { 1000.0f };
};

// Type index -> filter type. A non-finite index gives Bell; any other value is rounded and
// clamped to [0, 2]. BandPass is not a user-facing type (it is the detector's filter).
inline sdeq::dsp::FilterType toFilterType (float typeIndex) noexcept
{
    if (! std::isfinite (typeIndex))
        return sdeq::dsp::FilterType::Bell;

    const float rounded = std::round (typeIndex);
    if (rounded >= 2.0f)
        return sdeq::dsp::FilterType::HighShelf;
    if (rounded >= 1.0f)
        return sdeq::dsp::FilterType::LowShelf;
    return sdeq::dsp::FilterType::Bell;
}

// Audio thread safe (no allocation, no locks). Non-finite float fields pass through unchanged:
// the engine sanitizes them (Band::sanitize).
inline sdeq::dsp::BandParams toBandParams (const BandParamValues& v) noexcept
{
    sdeq::dsp::BandParams p;
    p.enabled = v.on >= 0.5f;
    p.type = toFilterType (v.type);
    p.freqHz = static_cast<double> (v.freqHz);
    p.q = static_cast<double> (v.q);
    p.gainDb = static_cast<double> (v.gainDb);
    p.thresholdDb = static_cast<double> (v.thresholdDb);
    p.ratio = static_cast<double> (v.ratio);
    p.maxCutDb = static_cast<double> (v.maxCutDb);
    p.attackMs = static_cast<double> (v.attackMs);
    p.releaseMs = static_cast<double> (v.releaseMs);
    p.externalKey = v.key >= 0.5f;  // index 1 = External; NaN is Internal
    p.detectorFollowsBand = v.detFollow >= 0.5f;
    p.detectorFreqHz = static_cast<double> (v.detFreqHz);
    return p;
}

} // namespace sdeq
