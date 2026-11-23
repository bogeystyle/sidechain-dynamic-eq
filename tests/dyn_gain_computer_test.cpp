#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <string>

#include "dsp/GainComputer.h"
#include "dyn_test_utils.h"

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();

static_assert (sdeq::dsp::kKneeDb == 6.0, "the grid's knee value 6 must be the engine's fixed knee");

constexpr double kThresholds[] = { -40.0, -20.0, 0.0 };
constexpr double kRatios[] = { 1.0, 1.5, 4.0, 20.0, 100.0 };
constexpr double kKnees[] = { 0.0, 6.0 };
constexpr double kMaxCuts[] = { 0.0, 6.0, 48.0 };
constexpr int kNumLevels = 481; // -100 .. +20 dB in 0.25 dB steps, exact in binary
constexpr std::size_t kGridPoints = 481 * 3 * 5 * 2 * 3; // 43290

double gridLevel (int i) { return -100.0 + 0.25 * static_cast<double> (i); }

template <typename Fn>
std::size_t forEachGridPoint (Fn&& fn)
{
    std::size_t count = 0;
    for (int i = 0; i < kNumLevels; ++i)
        for (const double thr : kThresholds)
            for (const double ratio : kRatios)
                for (const double knee : kKnees)
                    for (const double maxCut : kMaxCuts)
                    {
                        fn (gridLevel (i), thr, ratio, knee, maxCut);
                        ++count;
                    }
    return count;
}

std::string describe (double level, double thr, double ratio, double knee, double maxCut)
{
    char buf[128];
    std::snprintf (buf, sizeof buf, "L=%g T=%g ratio=%g W=%g maxCut=%g", level, thr, ratio, knee, maxCut);
    return buf;
}

} // namespace

TEST_CASE ("dyn oracle: soft knee anchors")
{
    struct Anchor { double level, expected; };
    constexpr Anchor anchors[] = { { -23.0, 0.0 }, { -20.0, 0.5625 }, { -17.0, 2.25 }, { -8.0, 9.0 } };
    constexpr double tol = 1e-12;

    sdeq::test::WorstError worst;
    for (const Anchor& a : anchors)
        worst.add (std::abs (sdeq::test::softKneeOracleDb (a.level, -20.0, 4.0, 6.0, 48.0) - a.expected),
                   "L=" + std::to_string (a.level));

    sdeq::test::logCalibration ("dyn oracle: soft knee anchors", worst.value, tol);
    CAPTURE (worst.where);
    CHECK (worst.allFinite);
    CHECK (worst.value <= tol);

    // The oracle's own edges: hard knee takes no division, and the cap applies last.
    CHECK (sdeq::test::softKneeOracleDb (-20.0, -20.0, 4.0, 0.0, 48.0) == 0.0);
    CHECK (sdeq::test::softKneeOracleDb (0.0, -40.0, 20.0, 6.0, 6.0) == 6.0);
}

TEST_CASE ("dyn gain computer: matches the oracle on a grid")
{
    constexpr double tol = 1e-12;
    sdeq::test::WorstError worst;

    const std::size_t count = forEachGridPoint ([&] (double level, double thr, double ratio, double knee, double maxCut) {
        const double lib = sdeq::dsp::reductionDb (level, thr, ratio, knee, maxCut);
        const double ref = sdeq::test::softKneeOracleDb (level, thr, ratio, knee, maxCut);
        const double err = std::abs (lib - ref);
        if (! (err <= worst.value)) // also true for NaN, which add() records separately
            worst.add (err, describe (level, thr, ratio, knee, maxCut));
    });

    REQUIRE (count == kGridPoints);
    REQUIRE (kGridPoints == 43290);
    sdeq::test::logCalibration ("dyn gain computer: grid vs oracle", worst.value, tol);
    CAPTURE (worst.where);
    CHECK (worst.allFinite);
    CHECK (worst.value <= tol);
}

TEST_CASE ("dyn gain computer: knee boundaries")
{
    using sdeq::dsp::reductionDb;
    constexpr double thr = -20.0, ratio = 4.0, knee = 6.0, maxCut = 48.0;
    constexpr double lower = thr - knee / 2.0; // -23
    constexpr double upper = thr + knee / 2.0; // -17
    const double s = 1.0 - 1.0 / ratio;

    // Lower knee edge: exactly 0, and the next representable level above is still ~0.
    CHECK (reductionDb (lower, thr, ratio, knee, maxCut) == 0.0);
    const double justAbove = reductionDb (std::nextafter (lower, kInf), thr, ratio, knee, maxCut);
    sdeq::test::logCalibration ("dyn gain computer: knee lower edge, next level up", std::abs (justAbove), 1e-12);
    CHECK (justAbove >= 0.0);
    CHECK (justAbove <= 1e-12);

    // Upper knee edge: the knee value s*W/2 and the linear formula s*over agree with the library.
    const double atUpper = reductionDb (upper, thr, ratio, knee, maxCut);
    const double upperErr = std::max (std::abs (atUpper - s * knee / 2.0), std::abs (atUpper - s * (upper - thr)));
    sdeq::test::logCalibration ("dyn gain computer: knee upper edge agreement", upperErr, 1e-12);
    CHECK (upperErr <= 1e-12);

    // Continuity: a 1e-9 dB step across either edge moves the reduction by less than 1e-8 dB.
    double worstJump = 0.0;
    for (const double edge : { lower, upper })
        for (const double sign : { -1.0, 1.0 })
            worstJump = std::max (worstJump, std::abs (reductionDb (edge + sign * 1e-9, thr, ratio, knee, maxCut)
                                                       - reductionDb (edge, thr, ratio, knee, maxCut)));
    sdeq::test::logCalibration ("dyn gain computer: knee edge continuity", worstJump, 1e-8);
    CHECK (std::isfinite (worstJump));
    CHECK (worstJump < 1e-8);
}

TEST_CASE ("dyn gain computer: clamps and identities")
{
    using sdeq::dsp::reductionDb;
    std::size_t ratioOneNonZero = 0, maxCutZeroNonZero = 0, aboveCap = 0, negative = 0, ratioClampMismatch = 0;

    const std::size_t count = forEachGridPoint ([&] (double level, double thr, double ratio, double knee, double maxCut) {
        const double r = reductionDb (level, thr, ratio, knee, maxCut);
        if (ratio == 1.0 && r != 0.0)
            ++ratioOneNonZero;
        if (maxCut == 0.0 && r != 0.0)
            ++maxCutZeroNonZero;
        if (! (r <= maxCut))
            ++aboveCap;
        if (! (r >= 0.0))
            ++negative;
        if (ratio == 100.0 && reductionDb (level, thr, 1000.0, knee, maxCut) != r)
            ++ratioClampMismatch;
    });

    REQUIRE (count == kGridPoints);
    CHECK (ratioOneNonZero == 0);
    CHECK (maxCutZeroNonZero == 0);
    CHECK (aboveCap == 0);
    CHECK (negative == 0);
    CHECK (ratioClampMismatch == 0);

    // A reduction that would exceed the cap returns the cap exactly; the cap itself tops out at 48.
    CHECK (reductionDb (0.0, -40.0, 20.0, 6.0, 6.0) == 6.0);
    CHECK (reductionDb (0.0, -80.0, 100.0, 6.0, 1000.0) == 48.0);

    // Monotone non-decreasing in the level, 0.01 dB steps across the whole range.
    std::size_t evaluations = 0, decreases = 0;
    for (const double ratio : { 1.5, 4.0, 100.0 })
        for (const double knee : { 0.0, 6.0 })
        {
            double previous = reductionDb (-100.0, -40.0, ratio, knee, 48.0);
            for (int i = 1; i <= 12000; ++i)
            {
                const double r = reductionDb (-100.0 + 0.01 * static_cast<double> (i), -40.0, ratio, knee, 48.0);
                if (r < previous)
                    ++decreases;
                previous = r;
                ++evaluations;
            }
        }
    REQUIRE (evaluations == 3 * 2 * 12000);
    CHECK (decreases == 0);
}

TEST_CASE ("dyn gain computer: non-finite inputs")
{
    using sdeq::dsp::reductionDb;
    std::size_t evaluations = 0, nonFinite = 0, notZero = 0;

    for (const double bad : { kNaN, kInf, -kInf })
    {
        // Each argument in turn goes bad while the rest stay valid and would give a real cut.
        const double results[] = {
            reductionDb (bad, -40.0, 20.0, 6.0, 48.0),  // level: exactly 0
            reductionDb (0.0, bad, 20.0, 6.0, 48.0),    // threshold
            reductionDb (0.0, -40.0, bad, 6.0, 48.0),   // ratio
            reductionDb (0.0, -40.0, 20.0, bad, 48.0),  // knee
            reductionDb (0.0, -40.0, 20.0, 6.0, bad),   // max cut
        };
        for (const double r : results)
        {
            ++evaluations;
            if (! std::isfinite (r))
                ++nonFinite;
        }
        if (results[0] != 0.0 || results[4] != 0.0) // bad level gives 0; bad max cut behaves as 0
            ++notZero;
    }

    REQUIRE (evaluations == 15);
    CHECK (nonFinite == 0);
    CHECK (notZero == 0);

    // A NaN ratio behaves as ratio 1 (no reduction); a NaN or negative max cut behaves as 0.
    CHECK (reductionDb (0.0, -40.0, kNaN, 6.0, 48.0) == 0.0);
    CHECK (reductionDb (0.0, -40.0, kNaN, 6.0, 48.0) == reductionDb (0.0, -40.0, 1.0, 6.0, 48.0));
    CHECK (reductionDb (0.0, -40.0, 20.0, 6.0, kNaN) == 0.0);
    CHECK (reductionDb (0.0, -40.0, 20.0, 6.0, -5.0) == 0.0);
}
