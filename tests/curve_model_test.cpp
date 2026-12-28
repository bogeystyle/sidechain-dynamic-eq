#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>

#include "dsp/EqResponse.h"
#include "plugin/CurveModel.h"
#include "plugin/ParamMap.h"

using sdeq::CurveBand;
using sdeq::dsp::FilterType;

namespace {
double bandDb (const CurveBand& b, double sr, double f)
{
    return sdeq::dsp::EqResponse::magnitudeDb (sdeq::dsp::makeCoeffs (b.type, sr, b.freqHz, b.q, b.gainDb), sr, f);
}
} // namespace

TEST_CASE ("curve model: all bands off is exactly 0 dB")
{
    const std::array<CurveBand, 4> bands {};
    for (const double f : { 20.0, 1000.0, 20000.0 })
        REQUIRE (sdeq::combinedResponseDb (bands, 48000.0, f) == 0.0);
}

TEST_CASE ("curve model: one bell hits its gain at its centre")
{
    std::array<CurveBand, 4> bands {};
    bands[0] = { true, FilterType::Bell, 1000.0, 1.0, -12.0 };
    REQUIRE (sdeq::combinedResponseDb (bands, 48000.0, 1000.0) == Catch::Approx (-12.0).margin (0.01));
    REQUIRE (sdeq::combinedResponseDb (bands, 48000.0, 20.0) > -0.5);
}

TEST_CASE ("curve model: two bands sum")
{
    std::array<CurveBand, 4> bands {};
    bands[0] = { true, FilterType::Bell, 1000.0, 1.0, -6.0 };
    bands[2] = { true, FilterType::HighShelf, 4000.0, 0.7, 5.0 };
    for (const double f : { 100.0, 1000.0, 5000.0 })
        REQUIRE (sdeq::combinedResponseDb (bands, 48000.0, f)
                 == Catch::Approx (bandDb (bands[0], 48000.0, f) + bandDb (bands[2], 48000.0, f)).margin (1e-9));
}

TEST_CASE ("curve model: shelf at 20 kHz with a 44.1 kHz host stays finite")
{
    std::array<CurveBand, 4> bands {};
    bands[3] = { true, FilterType::LowShelf, 20000.0, 1.0, -24.0 };
    for (double f = 20.0; f <= 20000.0; f *= std::pow (2.0, 1.0 / 3.0))
        REQUIRE (std::isfinite (sdeq::combinedResponseDb (bands, 44100.0, f)));
    REQUIRE (std::isfinite (sdeq::combinedResponseDb (bands, 44100.0, 20000.0)));
}

TEST_CASE ("curve model: non-positive sample rate counts as 48 kHz")
{
    std::array<CurveBand, 4> bands {};
    bands[1] = { true, FilterType::Bell, 2000.0, 2.0, 9.0 };
    for (const double f : { 200.0, 2000.0, 9000.0 })
    {
        REQUIRE (sdeq::combinedResponseDb (bands, 0.0, f) == sdeq::combinedResponseDb (bands, 48000.0, f));
        REQUIRE (sdeq::combinedResponseDb (bands, -1.0, f) == sdeq::combinedResponseDb (bands, 48000.0, f));
    }
}

TEST_CASE ("curve model: toCurveBand maps parameter values")
{
    sdeq::BandParamValues v;
    v.on = 1.0f;
    v.type = 2.0f;
    v.freqHz = 8000.0f;
    v.q = 0.7f;
    v.gainDb = 6.0f;
    const auto b = sdeq::toCurveBand (v);
    REQUIRE (b.on);
    REQUIRE (b.type == FilterType::HighShelf);
    REQUIRE (b.freqHz == Catch::Approx (8000.0));
    REQUIRE (b.q == Catch::Approx (0.7).epsilon (1e-6));
    REQUIRE (b.gainDb == Catch::Approx (6.0));
}

TEST_CASE ("curve model: a band's marker sits on its own curve")
{
    using sdeq::dsp::FilterType;
    for (const auto type : { FilterType::Bell, FilterType::LowShelf, FilterType::HighShelf })
        for (const double q : { 0.7, 1.0, 6.0 })
            for (const double gain : { -12.0, 9.0 })
            {
                std::array<sdeq::CurveBand, 4> bands {};
                bands[0] = { true, type, 1000.0, q, gain };
                REQUIRE (std::abs (sdeq::markerDb (bands[0]) - sdeq::combinedResponseDb (bands, 48000.0, 1000.0)) < 0.01);
            }
}
