#include <catch2/catch_test_macros.hpp>

#include "dsp/Svf.h"
#include "svf_test_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <string>
#include <vector>

using namespace sdeq::test;
using sdeq::dsp::FilterType;

namespace {

// Tolerances (D-05): uncalibrated starting values; the negative control below proves they
// still reject a wrong design, and every threshold test logs its measured worst error.
constexpr double kFloatTolDb = 0.01;
constexpr double kDoubleTolDb = 1e-6;
constexpr double kTimeTol = 1e-9;
constexpr std::size_t kIrCap = std::size_t { 1 } << 21;

constexpr std::array<double, 3> kRates { 44100.0, 48000.0, 96000.0 };
constexpr std::array<FilterType, 3> kTypes { FilterType::Bell, FilterType::LowShelf, FilterType::HighShelf };
constexpr std::array<double, 6> kFcs { 50.0, 250.0, 1000.0, 4000.0, 12000.0, 20000.0 };
constexpr std::array<double, 5> kQs { 0.3, 0.7071, 2.0, 8.0, 18.0 };
constexpr std::array<double, 4> kGains { -24.0, -9.0, 9.0, 24.0 };

struct Probe
{
    double freq, expectedDb, floatDb, doubleDb;
};

// Measures the library at (type, fs, fc, q, gain) and compares against a cookbook oracle
// designed at oracleFc (== fc for a real check, perturbed for the negative control).
// The IR length is asserted against cap, never silently truncated.
std::vector<Probe> measure (FilterType type, double fs, double fc, double q, double gainDb, double oracleFc,
                            const std::vector<double>& freqs, bool wantFloat, bool wantDouble,
                            std::size_t cap = kIrCap)
{
    const sdeq::dsp::SvfCoeffs c = sdeq::dsp::makeCoeffs (type, fs, fc, q, gainDb);
    const Biquad ref = cookbookDesign (toCookbookType (type), fs, oracleFc, q, gainDb);
    const std::size_t n = settleLength (c.g, c.k);
    const std::string label = describe (type, fs, fc, q, gainDb);
    CAPTURE (label);
    REQUIRE (n <= cap);

    const std::vector<double> hd = wantDouble ? impulseResponseDouble (c, n) : std::vector<double> {};
    const std::vector<double> hf = wantFloat ? impulseResponseFloat (c, n) : std::vector<double> {};

    std::vector<Probe> out;
    out.reserve (freqs.size());
    for (const double f : freqs)
    {
        const double w = 2.0 * std::numbers::pi * f / fs;
        Probe p { f, cookbookMagnitudeDb (ref, fs, f), 0.0, 0.0 };
        if (wantFloat)
            p.floatDb = 10.0 * std::log10 (goertzelMagSq (hf, w));
        if (wantDouble)
            p.doubleDb = 10.0 * std::log10 (goertzelMagSq (hd, w));
        out.push_back (p);
    }
    return out;
}

struct Worst
{
    WorstError flt, dbl;
    int configs = 0;
};

void accumulate (Worst& w, const std::vector<Probe>& probes, const std::string& label, bool wantFloat, bool wantDouble)
{
    ++w.configs;
    for (const Probe& p : probes)
    {
        if (wantFloat)
            w.flt.add (std::abs (p.floatDb - p.expectedDb), label);
        if (wantDouble)
            w.dbl.add (std::abs (p.doubleDb - p.expectedDb), label);
    }
}

// Main grid for one rate (or all rates when fsOnly < 0); oracleScale perturbs the oracle fc.
Worst runGrid (double fsOnly, bool bellOnly, bool wantFloat, bool wantDouble)
{
    Worst w;
    for (const double fs : kRates)
    {
        if (fsOnly > 0.0 && fs != fsOnly)
            continue;
        for (const FilterType type : kTypes)
        {
            if (bellOnly && type != FilterType::Bell)
                continue;
            for (const double fc : kFcs)
                for (const double q : kQs)
                    for (const double g : kGains)
                        accumulate (w, measure (type, fs, fc, q, g, fc, probeFreqs (fs, fc), wantFloat, wantDouble),
                                    describe (type, fs, fc, q, g), wantFloat, wantDouble);
        }
    }
    return w;
}

} // namespace

// Bell slice of the FILT-02 measurement path: impulse response + Goertzel against the
// cookbook oracle, 48 kHz only. Plan 02-04 extends this to the full rate/type grid.
TEST_CASE ("svf response: bell matches cookbook at 48 kHz", "[quick]")
{
    constexpr double fs = 48000.0;
    constexpr double tolDouble = 1e-6; // dB, double path
    constexpr double tolFloat = 0.01;  // dB, shipping float path
    WorstError worstDouble, worstFloat;
    int configs = 0;

    for (const double fc : { 250.0, 4000.0 })
        for (const double q : { 0.7071, 8.0 })
            for (const double gainDb : { -24.0, 24.0 })
            {
                ++configs;
                const std::string label = describe (FilterType::Bell, fs, fc, q, gainDb);
                const sdeq::dsp::SvfCoeffs c = sdeq::dsp::makeCoeffs (FilterType::Bell, fs, fc, q, gainDb);
                const Biquad ref = cookbookDesign (CookbookType::Peaking, fs, fc, q, gainDb);

                const std::size_t n = settleLength (c.g, c.k);
                CAPTURE (label);
                REQUIRE (n <= (1u << 21));

                const std::vector<double> hd = impulseResponseDouble (c, n);
                const std::vector<double> hf = impulseResponseFloat (c, n);
                const std::vector<double> freqs = probeFreqs (fs, fc);
                REQUIRE (freqs.size() == 27); // 24 log-spaced + fc/2, fc, 2 fc

                for (const double f : freqs)
                {
                    const double w = 2.0 * std::numbers::pi * f / fs;
                    const double expectedDb = cookbookMagnitudeDb (ref, fs, f);
                    worstDouble.add (std::abs (10.0 * std::log10 (goertzelMagSq (hd, w)) - expectedDb), label);
                    worstFloat.add (std::abs (10.0 * std::log10 (goertzelMagSq (hf, w)) - expectedDb), label);
                }
            }

    REQUIRE (configs == 8);

    logCalibration ("svf response: bell double path (dB)", worstDouble.value, tolDouble);
    logCalibration ("svf response: bell float path (dB)", worstFloat.value, tolFloat);

    CAPTURE (worstDouble.where, worstDouble.value);
    CHECK (worstDouble.allFinite);
    CHECK (worstDouble.value <= tolDouble);

    CAPTURE (worstFloat.where, worstFloat.value);
    CHECK (worstFloat.allFinite);
    CHECK (worstFloat.value <= tolFloat);
}

// A tolerance that cannot fail a wrong design is worthless: the shared constants must reject
// an oracle whose fc is off by 1% (float path) or 1e-5 relative (double path).
TEST_CASE ("svf response: tolerance rejects a wrong design", "[quick]")
{
    constexpr double fs = 48000.0, fc = 1000.0, q = 2.0;
    Worst wf, wd;
    for (const double g : { -9.0, 9.0 })
    {
        const std::vector<double> freqs = probeFreqs (fs, fc);
        accumulate (wf, measure (FilterType::Bell, fs, fc, q, g, fc * 1.01, freqs, true, false),
                    describe (FilterType::Bell, fs, fc, q, g), true, false);
        accumulate (wd, measure (FilterType::Bell, fs, fc, q, g, fc * (1.0 + 1e-5), freqs, false, true),
                    describe (FilterType::Bell, fs, fc, q, g), false, true);
    }
    REQUIRE (wf.configs == 2);
    REQUIRE (wd.configs == 2);

    logCalibration ("svf response: negative control float, fc +1% (dB, must EXCEED tol)", wf.flt.value, kFloatTolDb);
    logCalibration ("svf response: negative control double, fc +1e-5 (dB, must EXCEED tol)", wd.dbl.value, kDoubleTolDb);

    CHECK (wf.flt.allFinite);
    CHECK (wd.dbl.allFinite);
    CHECK (wf.flt.value > kFloatTolDb);
    CHECK (wd.dbl.value > kDoubleTolDb);
}

TEST_CASE ("svf response: grid row machinery", "[quick]")
{
    const Worst w = runGrid (48000.0, true, true, true);
    REQUIRE (w.configs == 120); // Bell x 6 fc x 5 Q x 4 gain
    logCalibration ("svf response: grid row 48k float (dB)", w.flt.value, kFloatTolDb);
    logCalibration ("svf response: grid row 48k double (dB)", w.dbl.value, kDoubleTolDb);
    CAPTURE (w.flt.where, w.dbl.where);
    CHECK (w.flt.allFinite);
    CHECK (w.dbl.allFinite);
    CHECK (w.flt.value <= kFloatTolDb);
    CHECK (w.dbl.value <= kDoubleTolDb);
}

TEST_CASE ("svf response: float path main grid", "[slow]")
{
    const Worst w = runGrid (-1.0, false, true, false);
    REQUIRE (w.configs == 1080);
    logCalibration ("svf response: main grid float (dB)", w.flt.value, kFloatTolDb);
    CAPTURE (w.flt.where, w.flt.value);
    CHECK (w.flt.allFinite);
    CHECK (w.flt.value <= kFloatTolDb);
}

TEST_CASE ("svf response: double path main grid", "[slow]")
{
    const Worst w = runGrid (-1.0, false, false, true);
    REQUIRE (w.configs == 1080);
    logCalibration ("svf response: main grid double (dB)", w.dbl.value, kDoubleTolDb);
    CAPTURE (w.dbl.where, w.dbl.value);
    CHECK (w.dbl.allFinite);
    CHECK (w.dbl.value <= kDoubleTolDb);
}

TEST_CASE ("svf response: bandpass", "[slow]")
{
    WorstError worstDb, worstLin;
    int configs = 0;
    for (const double fs : kRates)
        for (const double fc : kFcs)
            for (const double q : kQs)
            {
                ++configs;
                const std::string label = describe (FilterType::BandPass, fs, fc, q, 0.0);
                for (const Probe& p : measure (FilterType::BandPass, fs, fc, q, 0.0, fc, probeFreqs (fs, fc), true, false))
                {
                    if (p.expectedDb > -60.0)
                        worstDb.add (std::abs (p.floatDb - p.expectedDb), label);
                    else
                    {
                        // Deep stopband: float rounding floor dominates, so bound the linear magnitude.
                        const double meas = std::pow (10.0, p.floatDb / 20.0);
                        const double bound = 1.1 * std::pow (10.0, p.expectedDb / 20.0) + 1e-6;
                        worstLin.add (meas <= bound ? 0.0 : meas - bound, label);
                    }
                }
            }

    REQUIRE (configs == 90);
    logCalibration ("svf response: bandpass float above -60 dB (dB)", worstDb.value, kFloatTolDb);
    logCalibration ("svf response: bandpass stopband excess over bound (linear)", worstLin.value, 1e-12);
    CAPTURE (worstDb.where, worstLin.where);
    CHECK (worstDb.allFinite);
    CHECK (worstDb.value <= kFloatTolDb);
    CHECK (worstLin.allFinite);
    CHECK (worstLin.value == 0.0);
}

TEST_CASE ("svf response: impulse response equals cookbook biquad", "[slow]")
{
    WorstError worst;
    int configs = 0;
    constexpr std::size_t len = 256;

    auto check = [&] (FilterType type, double fs, double fc, double q, double g)
    {
        ++configs;
        const sdeq::dsp::SvfCoeffs c = sdeq::dsp::makeCoeffs (type, fs, fc, q, g);
        const std::vector<double> h = impulseResponseDouble (c, len);
        const std::vector<double> r = cookbookImpulseResponse (cookbookDesign (toCookbookType (type), fs, fc, q, g), len);
        double peak = 1.0, diff = 0.0;
        for (std::size_t i = 0; i < len; ++i)
        {
            peak = std::max (peak, std::abs (r[i]));
            const double d = std::abs (h[i] - r[i]);
            if (! std::isfinite (d))
                diff = std::numeric_limits<double>::infinity();
            else
                diff = std::max (diff, d);
        }
        worst.add (diff / peak, describe (type, fs, fc, q, g));
    };

    for (const double fs : kRates)
        for (const FilterType type : kTypes)
            for (const double fc : { 250.0, 1000.0, 4000.0, 12000.0, 20000.0 })
                for (const double q : kQs)
                    for (const double g : kGains)
                        check (type, fs, fc, q, g);
    for (const double fs : kRates)
        for (const double fc : kFcs)
            for (const double q : kQs)
                check (FilterType::BandPass, fs, fc, q, 0.0);

    REQUIRE (configs == 3 * 3 * 5 * 5 * 4 + 90);
    logCalibration ("svf response: IR vs cookbook (relative)", worst.value, kTimeTol);
    CAPTURE (worst.where, worst.value);
    CHECK (worst.allFinite);
    CHECK (worst.value <= kTimeTol);
}

TEST_CASE ("svf response: sine steady state cross-checks the measurement", "[slow]")
{
    WorstError worst;
    int cases = 0;
    constexpr std::size_t window = 8192;

    for (const double fs : kRates)
        for (const double f : { 200.0, 1000.0, 5000.0 })
        {
            ++cases;
            const sdeq::dsp::SvfCoeffs c = sdeq::dsp::makeCoeffs (FilterType::Bell, fs, 1000.0, 2.0, 12.0);
            const std::size_t settle = settleLength (c.g, c.k);
            REQUIRE (settle <= kIrCap);
            const double w = 2.0 * std::numbers::pi * f / fs;

            std::vector<float> buf (settle + window);
            for (std::size_t n = 0; n < buf.size(); ++n)
                buf[n] = static_cast<float> (std::sin (w * static_cast<double> (n)));
            sdeq::dsp::SvfState s;
            sdeq::dsp::process (c, s, buf.data(), static_cast<int> (buf.size()));

            const std::vector<double> y (buf.begin(), buf.end());
            const double measDb = 20.0 * std::log10 (sineAmplitude (y, w, settle));
            const double refDb = cookbookMagnitudeDb (cookbookDesign (CookbookType::Peaking, fs, 1000.0, 2.0, 12.0), fs, f);
            worst.add (std::abs (measDb - refDb), describe (FilterType::Bell, fs, 1000.0, 2.0, 12.0) + " f=" + std::to_string (f));
        }

    REQUIRE (cases == 9);
    logCalibration ("svf response: sine steady state (dB)", worst.value, kFloatTolDb);
    CAPTURE (worst.where, worst.value);
    CHECK (worst.allFinite);
    CHECK (worst.value <= kFloatTolDb);
}

TEST_CASE ("svf response: 20 Hz corners", "[slow]")
{
    WorstError worst;
    int configs = 0;

    for (const double fs : { 44100.0, 96000.0 })
    {
        const std::vector<double> freqs = logSpacedFreqs (20.0, std::min (20000.0, 0.49 * fs), 8);
        REQUIRE (freqs.size() == 8);
        for (const FilterType type : kTypes)
            for (const double q : { 0.7071, 4.0 })
                for (const double g : { -12.0, 12.0 })
                {
                    ++configs;
                    const std::string label = describe (type, fs, 20.0, q, g);
                    for (const Probe& p : measure (type, fs, 20.0, q, g, 20.0, freqs, true, false, std::size_t { 1 } << 22))
                        worst.add (std::abs (p.floatDb - p.expectedDb), label);
                }
    }

    REQUIRE (configs == 24);
    logCalibration ("svf response: 20 Hz corners float (dB)", worst.value, kFloatTolDb);
    CAPTURE (worst.where, worst.value);
    CHECK (worst.allFinite);
    CHECK (worst.value <= kFloatTolDb);
}
