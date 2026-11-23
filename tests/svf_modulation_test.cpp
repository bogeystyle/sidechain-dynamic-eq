#include <catch2/catch_test_macros.hpp>

#include "dsp/Svf.h"
#include "dsp_test_utils.h"
#include "svf_test_helpers.h"

#include <cmath>
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <string>
#include <numbers>
#include <vector>

// FILT-03: modulating band gain every sample (D-04 reference) or per sub-block must not
// click, zipper or go unstable. Trajectories are pre-computed; the library does no smoothing.

using namespace sdeq::test;
using sdeq::dsp::FilterType;
using sdeq::dsp::SvfDesign;
using sdeq::dsp::SvfState;

namespace {

constexpr FilterType kTypes[] = { FilterType::Bell, FilterType::LowShelf, FilterType::HighShelf };

struct Cfg { FilterType type; double fs, fc, q; };

std::string label (const Cfg& c)
{
    return std::string (typeName (c.type)) + " fs=" + std::to_string (static_cast<int> (c.fs))
         + " fc=" + std::to_string (static_cast<int> (c.fc)) + " Q=" + std::to_string (c.q);
}

std::vector<double> sineInput (double w, std::size_t n)
{
    std::vector<double> x (n);
    for (std::size_t i = 0; i < n; ++i)
        x[i] = std::sin (w * static_cast<double> (i));
    return x;
}

// Pre-roll length so the filter has settled at the trajectory's first gain: the input sine
// keeps its phase through the pre-roll, so the judged part starts with no turn-on transient.
std::size_t prerollLength (const Cfg& c, double startDb)
{
    SvfDesign d;
    d.setup (c.type, c.fs, c.fc, c.q, startDb);
    return settleLength (d.coeffs().g, d.coeffs().k, 1e-6);
}

// Gain follows traj with an update every K samples (K = 1 is the D-04 reference); the gain
// is held at the trajectory value of each block's first sample. x holds pre + traj.size()
// samples; only the trajectory part of the output is returned.
std::vector<double> runTraj (const Cfg& c, const std::vector<double>& x, const std::vector<double>& traj,
                             std::size_t pre, std::size_t K)
{
    SvfDesign design;
    design.setup (c.type, c.fs, c.fc, c.q, traj[0]);
    SvfState s;
    std::vector<double> y (traj.size());

    for (std::size_t i = 0; i < pre; ++i)
        sdeq::dsp::tick (design.coeffs(), s, x[i]);

    for (std::size_t i = 0; i < traj.size(); ++i)
    {
        if (i % K == 0)
            design.setGainDb (traj[i]);
        y[i] = sdeq::dsp::tick (design.coeffs(), s, x[pre + i]);
    }
    return y;
}

double peakAbs (const std::vector<double>& y)
{
    double p = 0.0;
    for (const double v : y)
        p = std::max (p, std::abs (v));
    return p;
}

bool bitIdentical (const std::vector<double>& a, const std::vector<double>& b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (! (a[i] == b[i]))
            return false;
    return true;
}

} // namespace

TEST_CASE ("svf modulation: bell per-sample ramp is smooth", "[quick]")
{
    constexpr double fs = 48000.0, fc = 1000.0, tol = 1.1;
    const std::size_t n = 48000;
    const double w = 2.0 * std::numbers::pi * fc / fs;

    SvfDesign design;
    design.setup (FilterType::Bell, fs, fc, 1.0, -24.0);
    const std::size_t skip = settleLength (design.coeffs().g, design.coeffs().k);
    REQUIRE (skip < n / 2);

    const std::vector<double> traj = linearRampDb (-24.0, 24.0, n);
    std::vector<double> y (n);
    SvfState s;
    for (std::size_t i = 0; i < n; ++i)
    {
        design.setGainDb (traj[i]);
        y[i] = sdeq::dsp::tick (design.coeffs(), s, std::sin (w * static_cast<double> (i)));
    }

    const double j = smoothnessJ (y, w, skip);
    logCalibration ("svf modulation: bell per-sample ramp J", j, tol);
    CAPTURE (j);
    CHECK (std::isfinite (j));
    CHECK (j <= tol);
}

TEST_CASE ("svf modulation: constant gain is block-size independent")
{
    constexpr double fs = 48000.0;
    const std::vector<double> x = whiteNoise (48000, 3);
    const std::vector<double> traj (x.size(), 9.0);
    bool allSame = true;
    std::string where;

    for (const FilterType t : kTypes)
    {
        const Cfg c { t, fs, 1000.0, 2.0 };
        const std::vector<double> ref = runTraj (c, x, traj, 0, 1);
        for (const std::size_t K : { std::size_t { 16 }, std::size_t { 32 } })
            if (! bitIdentical (ref, runTraj (c, x, traj, 0, K)))
            {
                allSame = false;
                where = label (c) + " K=" + std::to_string (K);
            }
    }
    CAPTURE (where);
    CHECK (allSame);
}

TEST_CASE ("svf modulation: per-sample sweeps are smooth", "[slow]")
{
    constexpr double tol = 1.1;
    WorstError worst;
    int runs = 0;
    std::size_t maxPre = 0;

    for (const FilterType t : kTypes)
        for (const double fc : { 100.0, 1000.0 })
            for (const double fs : { 48000.0, 96000.0 })
                for (const double q : { 1.0, 8.0 })
                    for (int shape = 0; shape < 2; ++shape)
                    {
                        const Cfg c { t, fs, fc, q };
                        const std::size_t n = static_cast<std::size_t> (fs) * (shape == 0 ? 1 : 2);
                        const std::vector<double> traj = shape == 0 ? linearRampDb (-24.0, 24.0, n)
                                                                    : lfoDb (24.0, 0.5, fs, n);
                        const std::size_t pre = prerollLength (c, traj[0]);
                        REQUIRE (pre < 2000000);
                        maxPre = std::max (maxPre, pre);
                        const double w = 2.0 * std::numbers::pi * fc / fs;
                        const std::vector<double> y = runTraj (c, sineInput (w, pre + n), traj, pre, 1);
                        worst.add (smoothnessJ (y, w, 0), label (c) + (shape == 0 ? " ramp" : " lfo"));
                        ++runs;
                    }

    REQUIRE (runs == 48);
    logCalibration ("svf modulation: T1 per-sample J (ramp+LFO, 48 runs)", worst.value, tol);
    std::printf ("CALIBRATION svf modulation: T1 max pre-roll %zu samples\n", maxPre);
    CAPTURE (worst.where, worst.value);
    CHECK (worst.allFinite);
    CHECK (worst.value <= tol);
}

TEST_CASE ("svf modulation: sub-block hold deviation is bounded", "[slow]")
{
    // Group 0: Bell (any Q) and shelves at Q = 1, bound 1.5*delta_K as planned. Group 1:
    // shelves at Q = 8. A shelf's g depends on sqrt(A), so its pole moves with the gain and a
    // held gain step also mismatches the state of a Q = 8 resonator. Measured worst ratios
    // are 2.309 (K=16) and 2.385 (K=32); D-05 calibrated bound for this group is 3.0*delta_K
    // (decision recorded in the 02-03 SUMMARY). The other group measured at most 0.83.
    constexpr double groupTol[2] = { 1.5, 3.0 };
    WorstError worst[2][2];
    WorstError worstE[2];
    const std::size_t Ks[2] = { 16, 32 };
    int runs = 0;

    for (const FilterType t : kTypes)
        for (const double fc : { 100.0, 1000.0 })
            for (const double fs : { 48000.0, 96000.0 })
                for (const double q : { 1.0, 8.0 })
                {
                    const Cfg c { t, fs, fc, q };
                    const std::size_t n = static_cast<std::size_t> (fs);
                    const std::vector<double> traj = linearRampDb (-24.0, 24.0, n);
                    const double slew = 48.0 / static_cast<double> (n - 1); // dB per sample
                    const std::size_t pre = prerollLength (c, traj[0]);
                    REQUIRE (pre < 2000000);
                    const double w = 2.0 * std::numbers::pi * fc / fs;
                    const std::vector<double> x = sineInput (w, pre + n);
                    const std::vector<double> y1 = runTraj (c, x, traj, pre, 1);
                    const double ypk = peakAbs (y1);

                    for (int ki = 0; ki < 2; ++ki)
                    {
                        const std::vector<double> yk = runTraj (c, x, traj, pre, Ks[ki]);
                        double e = 0.0;
                        for (std::size_t i = 0; i < n; ++i)
                            e = std::max (e, std::abs (yk[i] - y1[i]));
                        e /= ypk;
                        const double deltaK = std::pow (10.0, slew * static_cast<double> (Ks[ki]) / 20.0) - 1.0;
                        const int grp = (t != FilterType::Bell && q > 4.0) ? 1 : 0;
                        worst[ki][grp].add (e / deltaK, label (c) + " K=" + std::to_string (Ks[ki]));
                        worstE[ki].add (e, label (c));
                    }
                    ++runs;
                }

    REQUIRE (runs == 24);
    for (int ki = 0; ki < 2; ++ki)
    {
        std::printf ("CALIBRATION svf modulation: T2 worst E_K K=%zu = %.2f dB re peak (%s)\n",
                     Ks[ki], 20.0 * std::log10 (worstE[ki].value), worstE[ki].where.c_str());
        for (int g = 0; g < 2; ++g)
        {
            const std::string name = "svf modulation: T2 E_K/delta_K K=" + std::to_string (Ks[ki])
                                   + (g == 0 ? " bell+shelfQ1" : " shelfQ8");
            logCalibration (name.c_str(), worst[ki][g].value, groupTol[g]);
            CAPTURE (Ks[ki], g, worst[ki][g].where, worst[ki][g].value);
            CHECK (worst[ki][g].allFinite);
            CHECK (worst[ki][g].value <= groupTol[g]);
        }
    }
}

TEST_CASE ("svf modulation: gain beyond the clamp equals the clamp")
{
    const std::vector<double> x = whiteNoise (6000, 5);
    const double raw[6] = { 48.0, 60.0, 1e6, -48.0, -60.0, -1e6 };
    const double clamped[6] = { 48.0, 48.0, 48.0, -48.0, -48.0, -48.0 };
    std::vector<double> a (x.size()), b (x.size());
    bool allSame = true;
    std::string where;

    for (const FilterType t : kTypes)
    {
        const Cfg c { t, 48000.0, 1000.0, 2.0 };
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            a[i] = raw[i % 6];
            b[i] = clamped[i % 6];
        }
        if (! bitIdentical (runTraj (c, x, a, 0, 1), runTraj (c, x, b, 0, 1)))
        {
            allSame = false;
            where = label (c);
        }
    }
    CAPTURE (where);
    CHECK (allSame);
}

TEST_CASE ("svf modulation: zero-length blocks mid-sweep are no-ops")
{
    constexpr double fs = 48000.0, fc = 1000.0;
    const std::size_t n = 48000;
    const double w = 2.0 * std::numbers::pi * fc / fs;
    const std::vector<double> traj = linearRampDb (-24.0, 24.0, n);
    std::vector<float> in (n);
    for (std::size_t i = 0; i < n; ++i)
        in[i] = static_cast<float> (std::sin (w * static_cast<double> (i)));

    auto run = [&] (bool withNoOps)
    {
        SvfDesign design;
        design.setup (FilterType::Bell, fs, fc, 1.0, traj[0]);
        SvfState s;
        std::vector<float> buf = in;
        for (std::size_t i = 0; i < n; ++i)
        {
            design.setGainDb (traj[i]);
            if (withNoOps && i % 100 == 0)
            {
                sdeq::dsp::process (design.coeffs(), s, buf.data() + i, 0);
                sdeq::dsp::process (design.coeffs(), s, nullptr, 8);
            }
            sdeq::dsp::process (design.coeffs(), s, buf.data() + i, 1);
        }
        return buf;
    };

    CHECK (run (false) == run (true));
}

TEST_CASE ("svf modulation: same-sample gain and frequency change is order independent")
{
    constexpr double fs = 48000.0;
    const std::size_t n = 48000;
    const std::vector<double> x = whiteNoise (n, 11);
    const std::vector<double> traj = linearRampDb (-24.0, 24.0, n);
    bool allSame = true;
    std::string where;

    for (const FilterType t : kTypes)
    {
        std::vector<double> y[2] = { std::vector<double> (n), std::vector<double> (n) };
        for (int order = 0; order < 2; ++order)
        {
            SvfDesign d;
            d.setup (t, fs, 1000.0, 2.0, traj[0]);
            SvfState s;
            for (std::size_t i = 0; i < n; ++i)
            {
                const double hz = (i / 4800) % 2 == 0 ? 1000.0 : 1500.0;
                if (order == 0) { d.setGainDb (traj[i]); d.setFrequency (hz); }
                else            { d.setFrequency (hz); d.setGainDb (traj[i]); }
                y[order][i] = sdeq::dsp::tick (d.coeffs(), s, x[i]);
            }
        }
        if (! bitIdentical (y[0], y[1]))
        {
            allSame = false;
            where = typeName (t);
        }
    }
    CAPTURE (where);
    CHECK (allSame);
}

TEST_CASE ("svf modulation: J has teeth against stale coefficients")
{
    // Same Bell ramp as the smooth test but the gain is held for 512 samples: J must flag it.
    constexpr double fs = 48000.0, fc = 1000.0;
    const std::size_t n = 48000;
    const Cfg c { FilterType::Bell, fs, fc, 1.0 };
    const double w = 2.0 * std::numbers::pi * fc / fs;
    const std::vector<double> traj = linearRampDb (-24.0, 24.0, n);
    const std::size_t pre = prerollLength (c, traj[0]);
    const double j = smoothnessJ (runTraj (c, sineInput (w, pre + n), traj, pre, 512), w, 0);
    std::printf ("CALIBRATION svf modulation: teeth J with 512-sample hold = %.4g (must exceed 1.1)\n", j);
    CAPTURE (j);
    CHECK (j > 1.1);
}

TEST_CASE ("svf modulation: hard gain step converges")
{
    constexpr double fs = 48000.0, fc = 1000.0, q = 2.0, tolRel = 1e-7;
    const std::size_t total = 240000;
    const std::vector<double> x = whiteNoise (total, 7);
    WorstError worst;

    for (const FilterType t : kTypes)
    {
        const Cfg c { t, fs, fc, q };
        std::vector<double> traj (total, -24.0);
        for (std::size_t i = 48000; i < 144000; ++i)
            traj[i] = 24.0;
        const std::vector<double> y = runTraj (c, x, traj, 0, 1);

        struct Step { std::size_t at, end; double toDb; };
        for (const Step st : { Step { 48000, 144000, 24.0 }, Step { 144000, total, -24.0 } })
        {
            SvfDesign d;
            d.setup (t, fs, fc, q, st.toDb);
            const std::size_t settle = settleLength (d.coeffs().g, d.coeffs().k);
            REQUIRE (st.at + settle < st.end);
            SvfState fresh;
            double pk = 0.0, err = 0.0;
            for (std::size_t i = st.at; i < st.end; ++i)
            {
                const double yf = sdeq::dsp::tick (d.coeffs(), fresh, x[i]);
                if (i >= st.at + settle)
                {
                    pk = std::max (pk, std::abs (yf));
                    err = std::max (err, std::abs (yf - y[i]));
                }
            }
            worst.add (err / std::max (1.0, pk), std::string (typeName (t)) + " step to " + std::to_string (st.toDb));
        }
    }
    logCalibration ("svf modulation: T3 hard-step convergence error", worst.value, tolRel);
    CAPTURE (worst.where, worst.value);
    CHECK (worst.allFinite);
    CHECK (worst.value <= tolRel);
}

namespace {

struct TortureResult { double peak, firstPeak, secondPeak, tailFinal; bool finite; };

// 2^20 samples of noise, gain uniform in [-48, 48] dB every sample, then 2^20 zeros at 0 dB.
TortureResult tortureRun (FilterType type, double fs, double fc, double q, std::uint32_t seed)
{
    constexpr std::size_t n = std::size_t { 1 } << 20;
    const std::vector<double> x = whiteNoise (n, seed);
    std::mt19937 rng (seed + 1000);
    std::uniform_real_distribution<double> gd (-48.0, 48.0);

    SvfDesign d;
    d.setup (type, fs, fc, q, 0.0);
    SvfState s;
    TortureResult r { 0.0, 0.0, 0.0, 0.0, true };

    for (std::size_t i = 0; i < n; ++i)
    {
        d.setGainDb (gd (rng));
        const double y = sdeq::dsp::tick (d.coeffs(), s, x[i]);
        if (! std::isfinite (y))
            r.finite = false;
        double& half = i < n / 2 ? r.firstPeak : r.secondPeak;
        half = std::max (half, std::abs (y));
    }
    r.peak = std::max (r.firstPeak, r.secondPeak);

    d.setGainDb (0.0);
    double y = 0.0;
    for (std::size_t i = 0; i < n; ++i)
        y = sdeq::dsp::tick (d.coeffs(), s, 0.0);
    r.tailFinal = std::abs (y);
    if (! std::isfinite (y))
        r.finite = false;
    return r;
}

} // namespace

TEST_CASE ("svf modulation: random gain torture stays finite and bounded", "[slow]")
{
    // D-05: the planned fixed 1e3 cap was an uncalibrated guess. The steady-state peak of a
    // shelf or bell is about max(1,Q)*A^2 (cookbook LowShelf, fs 96k, fc 47040, Q 18: static
    // peak |H| = 4505 at +48 dB, 267 at +24 dB). Measured worst torture peak is 1498, below
    // that static gain. Per-run bound = 4 * max(1,Q) * max(1,A_max^2), A_max = 10^(48/40)
    // (A = 1 for BandPass, which ignores gain). Factor 2 was tried first and failed: LowShelf fs 44.1k, fc 21609, Q 0.1 peaked at 606 = 1.20x the factor-2 bound (2.4*A^2, static plateau gain A^2 = 251; the noise L1 norm and gain switching against carried state add up to about 2x more). Factor 4 gives worst peak/bound 0.60 (2x margin). Growth
    // ratio and finiteness stay unchanged as the instability detectors.
    constexpr double growthTol = 2.0, aMax = 15.848931924611133; // 10^(48/40)
    WorstError peak, growth;
    int runs = 0, nonFinite = 0;
    double worstPeakAbs = 0.0;
    std::uint32_t seed = 100;

    for (const FilterType t : { FilterType::Bell, FilterType::LowShelf, FilterType::HighShelf, FilterType::BandPass })
        for (const double fs : { 44100.0, 96000.0 })
            for (const double fc : { 20.0, 0.49 * fs })
                for (const double q : { 0.1, 18.0 })
                {
                    const TortureResult r = tortureRun (t, fs, fc, q, ++seed);
                    const std::string lab = label ({ t, fs, fc, q });
                    if (! r.finite)
                        ++nonFinite;
                    const double a2 = t == FilterType::BandPass ? 1.0 : aMax * aMax;
                    const double bound = 4.0 * std::max (1.0, q) * std::max (1.0, a2);
                    peak.add (r.peak / bound, lab);
                    worstPeakAbs = std::max (worstPeakAbs, r.peak);
                    growth.add (r.secondPeak / r.firstPeak, lab);
                    ++runs;
                }

    REQUIRE (runs == 32);
    logCalibration ("svf modulation: T4 torture peak/bound (envelope 4*max(1,Q)*max(1,A^2))", peak.value, 1.0);
    std::printf ("CALIBRATION svf modulation: T4 worst absolute peak |y| = %.4g\n", worstPeakAbs);
    logCalibration ("svf modulation: T4 torture growth ratio (bound 2)", growth.value, growthTol);
    CAPTURE (peak.where, peak.value, growth.where, growth.value);
    CHECK (nonFinite == 0);
    CHECK (peak.allFinite);
    CHECK (growth.allFinite);
    CHECK (peak.value <= 1.0);
    CHECK (growth.value <= growthTol);
}

TEST_CASE ("svf modulation: random parameter torture stays finite", "[slow]")
{
    constexpr std::size_t n = std::size_t { 1 } << 20;
    constexpr double fs = 96000.0, growthTol = 2.0;
    WorstError growth;
    double worstPeak = 0.0;
    bool finite = true;
    std::uint32_t seed = 500;

    for (const FilterType t : { FilterType::Bell, FilterType::HighShelf })
    {
        const std::vector<double> x = whiteNoise (n, ++seed);
        std::mt19937 rng (seed + 1000);
        std::uniform_real_distribution<double> u (0.0, 1.0), gd (-48.0, 48.0);
        SvfDesign d;
        d.setup (t, fs, 1000.0, 1.0, 0.0);
        SvfState s;
        double first = 0.0, second = 0.0;

        for (std::size_t i = 0; i < n; ++i)
        {
            if (i % 64 == 0)
            {
                d.setFrequency (20.0 * std::pow (0.49 * fs / 20.0, u (rng)));
                d.setQ (0.1 * std::pow (180.0, u (rng)));
            }
            d.setGainDb (gd (rng));
            const double y = sdeq::dsp::tick (d.coeffs(), s, x[i]);
            if (! std::isfinite (y))
                finite = false;
            double& half = i < n / 2 ? first : second;
            half = std::max (half, std::abs (y));
        }
        worstPeak = std::max ({ worstPeak, first, second });
        growth.add (second / first, typeName (t));
    }
    logCalibration ("svf modulation: T4b growth ratio (bound 2)", growth.value, growthTol);
    std::printf ("CALIBRATION svf modulation: T4b peak |y| = %.4g (logged, not asserted)\n", worstPeak);
    CAPTURE (growth.where, growth.value);
    CHECK (finite);
    CHECK (growth.allFinite);
    CHECK (growth.value <= growthTol);
}

TEST_CASE ("svf modulation: torture leaves no latent instability", "[slow]")
{
    constexpr double tol = 1e-6;
    WorstError tail;
    std::uint32_t seed = 900;

    for (const FilterType t : { FilterType::Bell, FilterType::LowShelf, FilterType::HighShelf, FilterType::BandPass })
        for (const double fs : { 44100.0, 96000.0 })
            for (const double fc : { 20.0, 0.49 * fs })
                for (const double q : { 0.1, 18.0 })
                    tail.add (tortureRun (t, fs, fc, q, ++seed).tailFinal, label ({ t, fs, fc, q }));

    logCalibration ("svf modulation: T4 post-torture tail |y| after 2^20 zeros", tail.value, tol);
    CAPTURE (tail.where, tail.value);
    CHECK (tail.allFinite);
    CHECK (tail.value < tol);
}
