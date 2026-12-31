#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "plugin/CurveGeometry.h"

using sdeq::CurveGeometry;
using sdeq::dsp::FilterType;

namespace {
constexpr CurveGeometry kGraph { 1.0, 1.0, 942.0, 352.0 };
}

TEST_CASE ("curve geometry: the graph spans 20 Hz to 20 kHz and 30 dB either way")
{
    REQUIRE (kGraph.xOf (20.0) == Catch::Approx (1.0));
    REQUIRE (kGraph.xOf (20000.0) == Catch::Approx (943.0));
    REQUIRE (kGraph.xOf (200.0) == Catch::Approx (1.0 + 942.0 / 3.0));
    REQUIRE (kGraph.yOf (30.0) == Catch::Approx (1.0));
    REQUIRE (kGraph.yOf (0.0) == Catch::Approx (177.0));
    REQUIRE (kGraph.yOf (-30.0) == Catch::Approx (353.0));
}

TEST_CASE ("curve geometry: a point's position gives back its band's frequency and gain")
{
    for (const auto type : { FilterType::Bell, FilterType::LowShelf, FilterType::HighShelf })
        for (double hz = 20.0; hz <= 20000.0; hz *= 1.37)
            for (double gain = -24.0; gain <= 24.0; gain += 3.7)
            {
                const auto at = kGraph.pointOf ({ true, type, hz, 1.0, gain });
                const auto back = kGraph.settingAt (type, at.x, at.y);
                CAPTURE (hz, gain);
                REQUIRE (back.freqHz == Catch::Approx (hz));
                REQUIRE (back.gainDb == Catch::Approx (gain).margin (1e-9));
            }
}

TEST_CASE ("curve geometry: positions beyond the limits give the limits")
{
    const auto low = kGraph.settingAt (FilterType::Bell, -400.0, 900.0);
    REQUIRE (low.freqHz == 20.0);
    REQUIRE (low.gainDb == -24.0);
    const auto high = kGraph.settingAt (FilterType::HighShelf, 2000.0, -50.0);
    REQUIRE (high.freqHz == Catch::Approx (20000.0));
    REQUIRE (high.gainDb == 24.0);
}
