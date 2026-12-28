#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <limits>

#include "plugin/ParamMap.h"

using sdeq::BandParamValues;
using sdeq::toBandParams;
using sdeq::dsp::FilterType;

TEST_CASE ("param map: every field maps to the matching BandParams field")
{
    BandParamValues v;
    v.on = 1.0f;
    v.type = 2.0f;
    v.freqHz = 2500.0f;
    v.q = 2.5f;
    v.gainDb = -3.0f;
    v.thresholdDb = -20.0f;
    v.ratio = 8.0f;
    v.maxCutDb = 12.0f;
    v.attackMs = 5.0f;
    v.releaseMs = 300.0f;
    v.key = 1.0f;
    v.detFollow = 0.0f;
    v.detFreqHz = 3000.0f;

    const auto p = toBandParams (v);
    CHECK (p.enabled);
    CHECK (p.type == FilterType::HighShelf);
    CHECK (p.freqHz == 2500.0);
    CHECK (p.q == 2.5);
    CHECK (p.gainDb == -3.0);
    CHECK (p.thresholdDb == -20.0);
    CHECK (p.ratio == 8.0);
    CHECK (p.maxCutDb == 12.0);
    CHECK (p.attackMs == 5.0);
    CHECK (p.releaseMs == 300.0);
    CHECK (p.externalKey);
    CHECK_FALSE (p.detectorFollowsBand);
    CHECK (p.detectorFreqHz == 3000.0);
}

TEST_CASE ("param map: type index 0/1/2 maps to Bell/LowShelf/HighShelf")
{
    CHECK (sdeq::toFilterType (0.0f) == FilterType::Bell);
    CHECK (sdeq::toFilterType (1.0f) == FilterType::LowShelf);
    CHECK (sdeq::toFilterType (2.0f) == FilterType::HighShelf);
}

TEST_CASE ("param map: NaN, negative and out-of-range type maps to a valid type")
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK (sdeq::toFilterType (nan) == FilterType::Bell);
    CHECK (sdeq::toFilterType (std::numeric_limits<float>::infinity()) == FilterType::Bell);
    CHECK (sdeq::toFilterType (-1.0f) == FilterType::Bell);
    CHECK (sdeq::toFilterType (2.6f) == FilterType::HighShelf);
    CHECK (sdeq::toFilterType (7.0f) == FilterType::HighShelf);
}

TEST_CASE ("param map: non-finite float fields pass through unchanged")
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    BandParamValues v;
    v.freqHz = nan;
    v.gainDb = inf;
    v.q = -inf;
    const auto p = toBandParams (v);
    CHECK (std::isnan (p.freqHz));
    CHECK (std::isinf (p.gainDb));
    CHECK (p.gainDb > 0.0);
    CHECK (std::isinf (p.q));
    CHECK (p.q < 0.0);
}

TEST_CASE ("param map: default values map to the table defaults")
{
    const auto p = toBandParams (BandParamValues {});
    CHECK_FALSE (p.enabled);
    CHECK (p.type == FilterType::Bell);
    CHECK (p.freqHz == 1000.0);
    CHECK (p.q == 1.0);
    CHECK (p.gainDb == 0.0);
    CHECK (p.thresholdDb == -30.0);
    CHECK (p.ratio == 4.0);
    CHECK (p.maxCutDb == 6.0);
    CHECK (p.attackMs == 10.0);
    CHECK (p.releaseMs == 150.0);
    CHECK_FALSE (p.externalKey);
    CHECK (p.detectorFollowsBand);
    CHECK (p.detectorFreqHz == 1000.0);
}
