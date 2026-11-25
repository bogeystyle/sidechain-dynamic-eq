#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

#include "plugin/Smoothing.h"

using sdeq::ControlSmoother;
using Mode = sdeq::ControlSmoother::Mode;

TEST_CASE ("smoothing: linear mode moves monotonically, uses the one-pole coefficient and snaps exactly")
{
    constexpr double fs = 48000.0;
    ControlSmoother s;
    s.prepare (fs, 16, 0.020, Mode::Linear);
    s.reset (0.25);
    REQUIRE (s.value() == 0.25);
    REQUIRE (s.settled());

    s.setTarget (1.0);
    const double a = 1.0 - std::exp (-16.0 / (fs * 0.020));
    s.step();
    REQUIRE_THAT (s.value(), Catch::Matchers::WithinAbs (0.25 + a * 0.75, 1e-12));

    double prev = s.value();
    for (int i = 0; i < 100000 && ! s.settled(); ++i)
    {
        const double v = s.step();
        REQUIRE (v >= prev);
        REQUIRE (v <= 1.0);
        prev = v;
    }
    REQUIRE (s.settled());
    REQUIRE (s.value() == 1.0);
}

TEST_CASE ("smoothing: log mode is geometric, never overshoots and settles on the exact target")
{
    ControlSmoother s;
    s.prepare (48000.0, 16, 0.020, Mode::Log);
    s.reset (100.0);
    s.setTarget (1234.5);

    const double a = 1.0 - std::exp (-16.0 / (48000.0 * 0.020));
    s.step();
    REQUIRE_THAT (s.value(), Catch::Matchers::WithinRel (std::exp (std::log (100.0) + a * (std::log (1234.5) - std::log (100.0))), 1e-12));

    double prev = s.value();
    for (int i = 0; i < 100000 && ! s.settled(); ++i)
    {
        const double v = s.step();
        REQUIRE (v >= prev);
        REQUIRE (v <= 1234.5);
        prev = v;
    }
    REQUIRE (s.settled());
    REQUIRE (s.value() == 1234.5);

    s.setTarget (50.0);  // downwards
    for (int i = 0; i < 100000 && ! s.settled(); ++i)
        REQUIRE (s.step() >= 50.0);
    REQUIRE (s.value() == 50.0);
}

TEST_CASE ("smoothing: a non-finite target is ignored")
{
    ControlSmoother s;
    s.prepare (48000.0, 16, 0.020, Mode::Linear);
    s.reset (2.0);
    s.setTarget (3.0);
    s.setTarget (std::nan (""));
    s.setTarget (INFINITY);
    for (int i = 0; i < 100000 && ! s.settled(); ++i)
        s.step();
    REQUIRE (s.value() == 3.0);
}
