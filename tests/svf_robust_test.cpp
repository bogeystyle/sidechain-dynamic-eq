#include <catch2/catch_test_macros.hpp>

#include "dsp/EqResponse.h"
#include "dsp/Svf.h"
#include "svf_test_helpers.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <random>
#include <vector>

using namespace sdeq::test;
using sdeq::dsp::FilterType;
using sdeq::dsp::SvfCoeffs;
using sdeq::dsp::SvfState;

namespace {
constexpr FilterType kAllTypes[] = { FilterType::Bell, FilterType::LowShelf, FilterType::HighShelf, FilterType::BandPass };

bool zeroOrNormal (double v)
{
    const int cls = std::fpclassify (v);
    return cls == FP_ZERO || cls == FP_NORMAL;
}
} // namespace

TEST_CASE ("svf robust: impulse decays to exact zero", "[quick]")
{
    const SvfCoeffs c = sdeq::dsp::makeCoeffs (FilterType::Bell, 48000.0, 1000.0, 2.0, 12.0);
    SvfState s;
    constexpr int n = 20000;
    int bad = 0;

    for (int i = 0; i < n; ++i)
    {
        const double y = sdeq::dsp::tick (c, s, i == 0 ? 1.0 : 0.0);
        bad += ! (zeroOrNormal (y) && zeroOrNormal (s.ic1eq) && zeroOrNormal (s.ic2eq));
    }

    CHECK (bad == 0);
    CHECK (s.ic1eq == 0.0);
    CHECK (s.ic2eq == 0.0);
}

TEST_CASE ("svf robust: low-frequency extreme never goes subnormal", "[slow]")
{
    const SvfCoeffs c = sdeq::dsp::makeCoeffs (FilterType::Bell, 96000.0, 20.0, 18.0, 24.0);
    const std::size_t settle = settleLength (c.g, c.k, 1e-32);
    REQUIRE (settle <= (1u << 26) / 3);
    const std::size_t n = 3 * settle;
    REQUIRE (n <= (1u << 26));

    SvfState s;
    std::size_t subnormal = 0;
    std::size_t firstZero = n; // first index where both states are exactly 0
    double y = 0.0;

    for (std::size_t i = 0; i < n; ++i)
    {
        y = sdeq::dsp::tick (c, s, i == 0 ? 1.0 : 0.0);
        subnormal += ! (zeroOrNormal (y) && zeroOrNormal (s.ic1eq) && zeroOrNormal (s.ic2eq));
        if (firstZero == n && s.ic1eq == 0.0 && s.ic2eq == 0.0)
            firstZero = i;
    }

    std::printf ("D2 N=%zu settle=%zu firstAllZeroIndex=%zu\n", n, settle, firstZero);
    std::fflush (stdout);
    CHECK (subnormal == 0);
    CHECK (s.ic1eq == 0.0);
    CHECK (s.ic2eq == 0.0);
    CHECK (y == 0.0);
    CHECK (firstZero <= n / 2);
}

TEST_CASE ("svf robust: silence stays silent", "[quick]")
{
    for (const FilterType type : kAllTypes)
    {
        const SvfCoeffs c = sdeq::dsp::makeCoeffs (type, 48000.0, 1000.0, 2.0, 12.0);
        SvfState s;
        std::vector<float> buf (4096);
        std::size_t nonZero = 0;

        for (int block = 0; block < 1000000 / 4096 + 1; ++block)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            sdeq::dsp::process (c, s, buf.data(), static_cast<int> (buf.size()));
            for (const float v : buf)
                nonZero += v != 0.0f; // also true for NaN
        }
        CAPTURE (typeName (type));
        CHECK (nonZero == 0);
    }
}

TEST_CASE ("svf robust: subnormal input stays finite", "[quick]")
{
    for (const FilterType type : kAllTypes)
    {
        const SvfCoeffs c = sdeq::dsp::makeCoeffs (type, 48000.0, 1000.0, 2.0, 12.0);
        SvfState s;
        std::vector<float> buf (10000, 1e-40f);
        sdeq::dsp::process (c, s, buf.data(), static_cast<int> (buf.size()));

        std::size_t nonFinite = 0;
        for (const float v : buf)
            nonFinite += ! std::isfinite (v);
        CAPTURE (typeName (type));
        CHECK (nonFinite == 0);
        CHECK (zeroOrNormal (s.ic1eq));
        CHECK (zeroOrNormal (s.ic2eq));
    }
}

TEST_CASE ("svf robust: block invariance", "[quick]")
{
    constexpr std::size_t total = 100000;
    std::mt19937 rng (1234);
    std::uniform_real_distribution<float> dist (-1.0f, 1.0f);
    std::vector<float> input (total);
    std::vector<double> gainDb (total);
    for (std::size_t i = 0; i < total; ++i)
    {
        input[i] = dist (rng);
        gainDb[i] = -24.0 + 48.0 * static_cast<double> (i) / static_cast<double> (total - 1);
    }

    for (const FilterType type : { FilterType::Bell, FilterType::LowShelf, FilterType::HighShelf })
    {
        std::vector<float> reference;
        for (const std::size_t chunk : { std::size_t { 1 }, std::size_t { 7 }, std::size_t { 64 }, std::size_t { 513 }, std::size_t { 4096 } })
        {
            sdeq::dsp::SvfDesign design;
            design.setup (type, 48000.0, 1000.0, 2.0, gainDb[0]);
            SvfState s;
            std::vector<float> buf = input;

            for (std::size_t start = 0; start < total; start += chunk)
            {
                const std::size_t end = std::min (total, start + chunk);
                for (std::size_t n = start; n < end; ++n)
                {
                    design.setGainDb (gainDb[n]);
                    sdeq::dsp::process (design.coeffs(), s, &buf[n], 1);
                }
            }

            if (chunk == 1)
                reference = buf;
            CAPTURE (typeName (type), chunk);
            CHECK (buf == reference);
        }
    }
}

// WR-01 (Phase 2 review): a NaN/Inf input sample must not latch the state. A non-finite
// input is treated as silence, so the output must equal a reference run where those samples
// are 0, bit for bit.
TEST_CASE ("svf robust: non-finite input sample is treated as silence", "[quick]")
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    constexpr int n = 1024;

    for (FilterType type : kAllTypes)
    {
        const SvfCoeffs c = sdeq::dsp::makeCoeffs (type, 48000.0, 1000.0, 2.0, 12.0);
        std::vector<float> bad (n), ref (n);
        for (int i = 0; i < n; ++i)
            bad[i] = ref[i] = static_cast<float> (0.5 * std::sin (0.13 * i));
        bad[100] = nan;
        bad[200] = inf;
        bad[300] = -inf;
        ref[100] = ref[200] = ref[300] = 0.0f;

        SvfState sb, sr;
        sdeq::dsp::process (c, sb, bad.data(), n);
        sdeq::dsp::process (c, sr, ref.data(), n);

        INFO ("type " << static_cast<int> (type));
        for (int i = 0; i < n; ++i)
        {
            REQUIRE (std::isfinite (bad[i]));
            REQUIRE (bad[i] == ref[i]);
        }
        REQUIRE (std::isfinite (sb.ic1eq));
        REQUIRE (std::isfinite (sb.ic2eq));
    }
}

// WR-01: a state that is already non-finite (overflow or caller corruption) resets to zero
// on the next sample instead of producing NaN forever.
TEST_CASE ("svf robust: non-finite state resets", "[quick]")
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    const SvfCoeffs c = sdeq::dsp::makeCoeffs (FilterType::Bell, 48000.0, 1000.0, 2.0, 12.0);

    SvfState s { nan, inf };
    const double y0 = sdeq::dsp::tick (c, s, 0.5);
    REQUIRE (y0 == 0.0);
    REQUIRE (s.ic1eq == 0.0);
    REQUIRE (s.ic2eq == 0.0);
    for (int i = 0; i < 64; ++i)
        REQUIRE (std::isfinite (sdeq::dsp::tick (c, s, 0.5)));
}

// WR-02: the UI curve never receives NaN. Each coefficient field set to NaN in turn must give
// a finite dB value; a NaN that reaches the magnitude gives the documented 0 dB.
TEST_CASE ("svf robust: eq response is finite for non-finite coefficients", "[quick]")
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const SvfCoeffs base = sdeq::dsp::makeCoeffs (FilterType::Bell, 48000.0, 1000.0, 2.0, 12.0);
    double SvfCoeffs::* fields[] = { &SvfCoeffs::g,  &SvfCoeffs::k,  &SvfCoeffs::a1, &SvfCoeffs::a2,
                                     &SvfCoeffs::a3, &SvfCoeffs::m0, &SvfCoeffs::m1, &SvfCoeffs::m2 };
    for (auto field : fields)
    {
        SvfCoeffs c = base;
        c.*field = nan;
        for (double f : { 20.0, 1000.0, 20000.0 })
            REQUIRE (std::isfinite (sdeq::dsp::EqResponse::magnitudeDb (c, 48000.0, f)));
    }
    SvfCoeffs c = base;
    c.m0 = nan;
    REQUIRE (sdeq::dsp::EqResponse::magnitudeDb (c, 48000.0, 1000.0) == 0.0);
}
