#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <utility>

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

TEST_CASE ("curve model: a cut comes off its own band's gain")
{
    std::array<CurveBand, 4> bands {};
    bands[0] = { true, FilterType::Bell, 200.0, 2.0, 3.0 };
    bands[1] = { true, FilterType::HighShelf, 5000.0, 0.8, 0.0 };
    bands[2] = { false, FilterType::Bell, 1000.0, 1.0, 0.0 };
    const auto live = sdeq::withReductions (bands, { 9.0, 4.0, 12.0, 0.0 });
    REQUIRE (live[0].gainDb == -6.0);
    REQUIRE (live[1].gainDb == -4.0);
    REQUIRE (sdeq::combinedResponseDb (live, 48000.0, 200.0) == Catch::Approx (-6.0).margin (0.05));
    // Band 3 is off, so its cut changes nothing.
    auto without = live;
    without[2] = {};
    REQUIRE (sdeq::combinedResponseDb (live, 48000.0, 1000.0) == sdeq::combinedResponseDb (without, 48000.0, 1000.0));
}

namespace {
constexpr double kWidth = 942.0;
constexpr double kRange = 30.0;

double hzAt (double x) { return sdeq::ui::kFrequencyScale.toValue (x / kWidth); }

// The largest gap, inside the graph, between the true curve and straight lines from point to point.
double worstDrawingError (const std::array<CurveBand, 4>& bands, double sampleRate = 48000.0)
{
    const auto points = sdeq::curvePoints (bands, sampleRate, kWidth);
    const sdeq::CurveFilters filters (bands, sampleRate);
    const auto shown = [] (double db) { return std::clamp (db, -kRange, kRange); };
    double worst = 0.0;
    std::size_t j = 0;
    for (double x = 0.0; x <= kWidth; x += 0.05)
    {
        while (j + 2 < points.size() && points[j + 1].x < x)
            ++j;
        const auto& a = points[j];
        const auto& b = points[j + 1];
        const double t = (x - a.x) / (b.x - a.x);
        const double drawn = shown (a.db + t * (b.db - a.db));
        worst = std::max (worst, std::abs (drawn - shown (filters.responseDb (hzAt (x)))));
    }
    return worst;
}
} // namespace

TEST_CASE ("curve model: the drawn line stays within 0.25 dB of the true curve")
{
    double worst = 0.0;
    for (const auto type : { FilterType::Bell, FilterType::LowShelf, FilterType::HighShelf })
        for (const double q : { 1.0, 6.0, 18.0 })
            for (const double gain : { 24.0, 12.0, -12.0, -24.0 })
                for (const auto& [hz, sampleRate] : { std::pair { 20.0, 48000.0 }, std::pair { 61.3, 96000.0 }, std::pair { 1007.0, 48000.0 },
                                                      std::pair { 9100.0, 44100.0 }, std::pair { 20000.0, 48000.0 }, std::pair { 20000.0, 44100.0 } })
                {
                    std::array<CurveBand, 4> bands {};
                    bands[1] = { true, type, hz, q, gain };
                    const double error = worstDrawingError (bands, sampleRate);
                    CAPTURE (static_cast<int> (type), q, gain, hz, sampleRate, error);
                    CHECK (error <= 0.25);
                    worst = std::max (worst, error);
                }
    std::printf ("worst drawing error %.3f dB\n", worst);
    CHECK (worst > 0.0);
}

TEST_CASE ("curve model: four sharp bands on top of each other are drawn as accurately")
{
    std::array<CurveBand, 4> bands {};
    bands[0] = { true, FilterType::Bell, 1000.0, 18.0, 20.0 };
    bands[1] = { true, FilterType::Bell, 1012.0, 18.0, -22.0 };
    bands[2] = { true, FilterType::LowShelf, 1005.0, 6.0, -9.0 };
    bands[3] = { true, FilterType::HighShelf, 1100.0, 12.0, 7.0 };
    REQUIRE (worstDrawingError (bands) <= 0.25);
}

TEST_CASE ("curve model: the drawn points are in order, span the width and lie on the curve")
{
    std::array<CurveBand, 4> bands {};
    bands[0] = { true, FilterType::Bell, 20.0, 18.0, -24.0 };
    bands[1] = { true, FilterType::HighShelf, 20000.0, 18.0, 24.0 };
    bands[2] = { true, FilterType::Bell, 700.0, 6.0, 12.0 };
    for (const double sampleRate : { 44100.0, 48000.0, 0.0 })
    {
        const auto points = sdeq::curvePoints (bands, sampleRate, kWidth);
        REQUIRE (points.size() > 900);
        REQUIRE (points.size() < 1500);
        REQUIRE (points.front().x == 0.0);
        REQUIRE (points.back().x == kWidth);
        for (std::size_t i = 0; i < points.size(); ++i)
        {
            if (i > 0)
                REQUIRE (points[i].x > points[i - 1].x);
            REQUIRE (std::isfinite (points[i].db));
            REQUIRE (std::abs (points[i].db - sdeq::combinedResponseDb (bands, sampleRate, hzAt (points[i].x))) < 1e-9);
        }
    }
}
