// Knob travel for the editor. UI only: the frozen parameter ranges and skews are untouched.

#include "plugin/editor/KnobScale.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;
using sdeq::ui::KnobScale;

TEST_CASE ("knob scale: frequency travel is logarithmic, like the curve's axis")
{
    const KnobScale s { 20.0, 20000.0 };
    REQUIRE (s.toValue (0.0) == Approx (20.0));
    REQUIRE (s.toValue (1.0 / 3.0) == Approx (200.0));
    REQUIRE (s.toValue (2.0 / 3.0) == Approx (2000.0));
    REQUIRE (s.toValue (1.0) == Approx (20000.0));
    REQUIRE (s.toProportion (200.0) == Approx (1.0 / 3.0));
}

TEST_CASE ("knob scale: an offset lets a range start at zero")
{
    const KnobScale s { 0.0, 500.0, 1.0 };  // attack
    REQUIRE (s.toValue (0.0) == Approx (0.0).margin (1e-9));
    REQUIRE (s.toValue (0.5) == Approx (21.383).epsilon (1e-3));
    REQUIRE (s.toValue (1.0) == Approx (500.0));
}

TEST_CASE ("knob scale: round trips, rises, and stays inside the range")
{
    for (const KnobScale s : { KnobScale { 20.0, 20000.0 }, KnobScale { 0.1, 18.0 }, KnobScale { 0.0, 500.0, 1.0 } })
    {
        double previous = -1.0;
        for (int i = 0; i <= 100; ++i)
        {
            const double p = i / 100.0, v = s.toValue (p);
            REQUIRE (v > previous);
            REQUIRE (s.toProportion (v) == Approx (p).margin (1e-9));
            previous = v;
        }
        REQUIRE (s.toValue (-0.5) >= s.lo);
        REQUIRE (s.toValue (1.5) <= s.hi);
        REQUIRE (s.toProportion (s.lo - 10.0) >= 0.0);
        REQUIRE (s.toProportion (s.hi * 2.0) <= 1.0);
    }
}
