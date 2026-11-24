#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "dsp/Ballistics.h"
#include "dyn_test_utils.h"

namespace {

namespace dsp = sdeq::dsp;

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr double kStepDb = 9.0;
constexpr double kRates[] = { 44100.0, 48000.0, 96000.0 };

// The exact one-pole fractions 1 - 1/e and 1/e. The rounded 0.632 and 0.368 are off by 1.2e-4,
// which is 3 samples at tau * fs = 9600, so they could not meet a 1-sample tolerance.
const double kRiseFraction = 1.0 - std::exp (-1.0);
const double kFallFraction = std::exp (-1.0);

// Target 9 dB for attackLen steps, then 0 for releaseLen steps; one output per step.
std::vector<double> stepTrace (double attackCoef, double releaseCoef, std::size_t attackLen, std::size_t releaseLen)
{
    dsp::Ballistics b;
    b.setCoefficients (attackCoef, releaseCoef);

    std::vector<double> y;
    y.reserve (attackLen + releaseLen);
    for (std::size_t n = 0; n < attackLen; ++n)
        y.push_back (b.step (kStepDb));
    for (std::size_t n = 0; n < releaseLen; ++n)
        y.push_back (b.step (0.0));
    return y;
}

// Timing convention: index 0 after a step holds the value one sample after it, so the time in
// samples is the crossing index plus 1, and the exact one-pole then crosses at tau * fs.
double riseTimeSamples (const std::vector<double>& y)
{
    return sdeq::test::crossingTime (y, 0, kStepDb * kRiseFraction, true) + 1.0;
}

double fallTimeSamples (const std::vector<double>& y, std::size_t releaseStart)
{
    const double v0 = y[releaseStart - 1];
    return sdeq::test::crossingTime (y, releaseStart, v0 * kFallFraction, false) + 1.0;
}

std::size_t samplesFor (double count)
{
    return static_cast<std::size_t> (std::lround (count));
}

} // namespace

TEST_CASE ("dyn oracle: crossing helper on an exact exponential")
{
    constexpr double tauSamples = 480.0;
    constexpr std::size_t n = 4800;
    constexpr double tol = 1e-3;

    std::vector<double> rise (n), fall (n);
    for (std::size_t i = 0; i < n; ++i)
    {
        rise[i] = 1.0 - std::exp (-static_cast<double> (i) / tauSamples);
        fall[i] = std::exp (-static_cast<double> (i) / tauSamples);
    }

    const double riseErr = std::abs (sdeq::test::crossingTime (rise, 0, 1.0 - std::exp (-1.0), true) - tauSamples);
    const double fallErr = std::abs (sdeq::test::crossingTime (fall, 0, std::exp (-1.0), false) - tauSamples);
    sdeq::test::logCalibration ("dyn oracle: crossing helper, rising", riseErr, tol);
    sdeq::test::logCalibration ("dyn oracle: crossing helper, falling", fallErr, tol);
    CHECK (riseErr <= tol);
    CHECK (fallErr <= tol);

    // Relative to start, and NaN when the level is never crossed, so a missing crossing cannot pass.
    const double shifted = sdeq::test::crossingTime (rise, 100, 1.0 - std::exp (-1.0), true);
    CHECK (std::abs (shifted - (tauSamples - 100.0)) <= tol);
    CHECK (std::isnan (sdeq::test::crossingTime (rise, 0, 2.0, true)));
    CHECK (std::isnan (sdeq::test::crossingTime (fall, 0, -1.0, false)));
}

TEST_CASE ("dyn ballistics: attack and release time constants")
{
    constexpr double tausMs[] = { 1.0, 10.0, 100.0 };
    constexpr double tolSamples = 1.0;

    sdeq::test::WorstError worst;
    std::size_t runsEqual = 0, runsSplit = 0;
    double worstRiseOffset = 0.0, worstFallOffset = 0.0; // signed, in samples

    for (const double tauMs : tausMs)
        for (const double fs : kRates)
            // Equal attack and release (the B1 definition), then release = 2 * attack so the
            // two branches cannot be confused with each other.
            for (const double releaseMul : { 1.0, 2.0 })
            {
                const double tauSamples = tauMs * 1e-3 * fs;
                const std::size_t attackLen = samplesFor (20.0 * tauSamples);
                const std::size_t releaseLen = samplesFor (20.0 * tauSamples * releaseMul);
                const std::vector<double> y = stepTrace (dsp::onePoleCoef (tauMs * 1e-3, fs),
                                                         dsp::onePoleCoef (tauMs * 1e-3 * releaseMul, fs),
                                                         attackLen, releaseLen);

                const double riseOffset = riseTimeSamples (y) - tauSamples;
                const double fallOffset = fallTimeSamples (y, attackLen) - tauSamples * releaseMul;
                const std::string label = "tau=" + std::to_string (tauMs) + "ms fs=" + std::to_string (fs)
                                          + " releaseMul=" + std::to_string (releaseMul);
                worst.add (std::abs (riseOffset), label + " attack");
                worst.add (std::abs (fallOffset), label + " release");
                if (std::abs (riseOffset) > std::abs (worstRiseOffset) || std::isnan (riseOffset))
                    worstRiseOffset = riseOffset;
                if (std::abs (fallOffset) > std::abs (worstFallOffset) || std::isnan (fallOffset))
                    worstFallOffset = fallOffset;
                ++(releaseMul == 1.0 ? runsEqual : runsSplit);
            }

    REQUIRE (runsEqual == 9);
    REQUIRE (runsSplit == 9);
    sdeq::test::logCalibration ("dyn ballistics: time constants (B1)", worst.value, tolSamples);
    std::printf ("INFO dyn ballistics B1 signed worst offset in samples: attack %+.3e, release %+.3e\n",
                 worstRiseOffset, worstFallOffset);
    CAPTURE (worst.where);
    CHECK (worst.allFinite);
    CHECK (worst.value <= tolSamples);
}

TEST_CASE ("dyn ballistics: detector-cycle floor")
{
    constexpr double tolSamples = 1.0;
    sdeq::test::WorstError worst;
    std::size_t runs = 0;

    for (const double fs : kRates)
        for (const bool floored : { true, false })
        {
            // 1 ms attack on a 60 Hz detector: one-cycle floor gives 1/60 s, no floor gives 1 ms.
            const double tauSec = dsp::flooredTauSec (1.0, 60.0, floored ? 1.0 : 0.0);
            const double expectedSamples = (floored ? 1.0 / 60.0 : 1e-3) * fs;
            const double a = dsp::onePoleCoef (tauSec, fs);
            const std::vector<double> y = stepTrace (a, a, samplesFor (20.0 * expectedSamples), 0);

            worst.add (std::abs (riseTimeSamples (y) - expectedSamples),
                       std::string (floored ? "floored" : "unfloored") + " fs=" + std::to_string (fs));
            ++runs;
        }

    REQUIRE (runs == 6);
    sdeq::test::logCalibration ("dyn ballistics: detector-cycle floor (B2)", worst.value, tolSamples);
    CAPTURE (worst.where);
    CHECK (worst.allFinite);
    CHECK (worst.value <= tolSamples);
}

TEST_CASE ("dyn ballistics: snap, tie and non-finite target")
{
    constexpr double fs = 48000.0;
    const double a = dsp::onePoleCoef (0.1, fs); // 100 ms, attack = release

    // Snap: hold 12 dB for 40 tau, release, and look at where the value becomes exactly 0.
    dsp::Ballistics b;
    b.setCoefficients (a, a);
    for (std::size_t n = 0; n < samplesFor (40.0 * 0.1 * fs); ++n)
        b.step (12.0);
    const double v0 = b.value();
    sdeq::test::logCalibration ("dyn ballistics: hold reaches 12 dB (B3)", std::abs (v0 - 12.0), 1e-6);
    CHECK (std::abs (v0 - 12.0) <= 1e-6);

    // Release index 0 is the first step(0) output and holds v0 * a, so index k holds v0 * a^(k+1).
    const double lSteps = std::log (v0 / dsp::kReductionSnapDb) / (-std::log (a));
    const std::size_t floorL = static_cast<std::size_t> (std::floor (lSteps));
    std::vector<double> release;
    release.reserve (floorL + 1001);
    for (std::size_t k = 0; k <= floorL + 1000; ++k)
        release.push_back (b.step (0.0));
    REQUIRE (release.size() == floorL + 1001);
    REQUIRE (floorL > 2);

    std::size_t nonZeroAfter = 0, negative = 0;
    for (std::size_t k = floorL + 1; k < release.size(); ++k)
        if (release[k] != 0.0)
            ++nonZeroAfter;
    for (const double v : release)
        if (! (v >= 0.0))
            ++negative;
    CAPTURE (lSteps, floorL);
    CHECK (release[floorL - 2] > 0.0);
    CHECK (nonZeroAfter == 0);
    CHECK (negative == 0);

    // Tie: a step with coefficients (0, 0) lands exactly on the target (0 through the snap);
    // with the real coefficients restored, a target equal to the value leaves it unchanged.
    for (const double target : { 0.0, 3.5, 9.0 })
    {
        dsp::Ballistics t;
        t.setCoefficients (0.0, 0.0);
        t.step (target);
        REQUIRE (t.value() == target);

        t.setCoefficients (a, a);
        std::size_t moved = 0;
        for (int i = 0; i < 10; ++i)
            if (t.step (target) != target)
                ++moved;
        CAPTURE (target);
        CHECK (moved == 0);
    }

    // NaN, +inf, -inf and a negative target all count as 0: the value decays, finite and >= 0.
    std::size_t badRuns = 0, violations = 0;
    for (const double badTarget : { kNaN, kInf, -kInf, -5.0 })
    {
        const double fast = dsp::onePoleCoef (0.01, fs);
        dsp::Ballistics t;
        t.setCoefficients (fast, fast);
        for (int i = 0; i < 20000; ++i)
            t.step (12.0);

        double previous = t.value();
        for (int i = 0; i < 100; ++i)
        {
            const double out = t.step (badTarget);
            if (! std::isfinite (out) || ! (out >= 0.0) || ! (out < previous))
                ++violations;
            previous = out;
        }
        ++badRuns;
    }
    REQUIRE (badRuns == 4);
    CHECK (violations == 0);
}

TEST_CASE ("dyn ballistics: slow attack toward a tiny target engages and keeps rising")
{
    constexpr double fs = 48000.0;
    constexpr double target = 0.01;
    const double a = dsp::onePoleCoef (1.0, fs); // 1000 ms attack
    dsp::Ballistics b;
    b.setCoefficients (a, a);

    double prev = b.step (target);
    CHECK (prev > 0.0);
    bool rising = true;
    for (int n = 0; n < 1000; ++n)
    {
        const double v = b.step (target);
        rising = rising && v > prev;
        prev = v;
    }
    CHECK (rising);

    // Release to rest still snaps to exactly 0.
    dsp::Ballistics c;
    c.setCoefficients (0.5, 0.5);
    c.step (1.0);
    for (int n = 0; n < 200; ++n)
        c.step (0.0);
    CHECK (c.value() == 0.0);
}
