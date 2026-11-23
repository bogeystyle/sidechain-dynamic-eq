#pragma once

// Independent reference for the filter tests: RBJ cookbook biquads (Q form), an impulse
// response spectrum probe and a few measurement helpers. Plain standard C++ that knows
// nothing about the filter under test, so a bug in the filter cannot hide in the oracle.

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <numbers>
#include <random>
#include <string>
#include <vector>

namespace sdeq::test {

enum class CookbookType { Peaking, LowShelf, HighShelf, BandPass0dB };

struct Biquad { double b0, b1, b2, a0, a1, a2; };

// RBJ Audio EQ Cookbook, Q form: alpha = sin(w0) / (2 Q), A = 10^(gainDb / 40).
inline Biquad cookbookDesign (CookbookType type, double fs, double f0, double q, double gainDb)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = 2.0 * std::numbers::pi * f0 / fs;
    const double alpha = std::sin (w0) / (2.0 * q);
    const double c = std::cos (w0);
    const double sA = std::sqrt (A);

    switch (type)
    {
        case CookbookType::Peaking:
            return { 1.0 + alpha * A, -2.0 * c, 1.0 - alpha * A,
                     1.0 + alpha / A, -2.0 * c, 1.0 - alpha / A };

        case CookbookType::LowShelf:
            return { A * ((A + 1.0) - (A - 1.0) * c + 2.0 * sA * alpha),
                     2.0 * A * ((A - 1.0) - (A + 1.0) * c),
                     A * ((A + 1.0) - (A - 1.0) * c - 2.0 * sA * alpha),
                     (A + 1.0) + (A - 1.0) * c + 2.0 * sA * alpha,
                     -2.0 * ((A - 1.0) + (A + 1.0) * c),
                     (A + 1.0) + (A - 1.0) * c - 2.0 * sA * alpha };

        case CookbookType::HighShelf:
            return { A * ((A + 1.0) + (A - 1.0) * c + 2.0 * sA * alpha),
                     -2.0 * A * ((A - 1.0) + (A + 1.0) * c),
                     A * ((A + 1.0) + (A - 1.0) * c - 2.0 * sA * alpha),
                     (A + 1.0) - (A - 1.0) * c + 2.0 * sA * alpha,
                     2.0 * ((A - 1.0) - (A + 1.0) * c),
                     (A + 1.0) - (A - 1.0) * c - 2.0 * sA * alpha };

        case CookbookType::BandPass0dB:
            break;
    }

    // Band-pass, constant 0 dB peak gain.
    return { alpha, 0.0, -alpha, 1.0 + alpha, -2.0 * c, 1.0 - alpha };
}

// |H(e^jw)| in dB at f Hz, evaluated with complex arithmetic.
inline double cookbookMagnitudeDb (const Biquad& b, double fs, double f)
{
    const std::complex<double> z1 = std::polar (1.0, -2.0 * std::numbers::pi * f / fs);
    const std::complex<double> z2 = z1 * z1;
    const std::complex<double> num = b.b0 + b.b1 * z1 + b.b2 * z2;
    const std::complex<double> den = b.a0 + b.a1 * z1 + b.a2 * z2;
    return 20.0 * std::log10 (std::abs (num) / std::abs (den));
}

// Direct form I, coefficients normalized by a0, impulse in.
inline std::vector<double> cookbookImpulseResponse (const Biquad& b, std::size_t n)
{
    const double b0 = b.b0 / b.a0, b1 = b.b1 / b.a0, b2 = b.b2 / b.a0;
    const double a1 = b.a1 / b.a0, a2 = b.a2 / b.a0;
    std::vector<double> h (n);
    double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;

    for (std::size_t i = 0; i < n; ++i)
    {
        const double x = i == 0 ? 1.0 : 0.0;
        const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        h[i] = y;
    }
    return h;
}

// |sum h[n] e^(-j w n)|^2 by the Goertzel recurrence; valid for any real w.
inline double goertzelMagSq (const std::vector<double>& h, double w)
{
    const double c2 = 2.0 * std::cos (w);
    double s1 = 0.0, s2 = 0.0;

    for (const double v : h)
    {
        const double s0 = v + c2 * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return s1 * s1 + s2 * s2 - c2 * s1 * s2;
}

// Samples until the SVF impulse response has decayed to eps (25 percent margin on the
// exponent), from the analytic pole radius of the (g, k) system. Returns the largest
// size_t when the poles sit on or outside the unit circle, so a caller's length cap
// rejects the case instead of silently truncating.
inline std::size_t settleLength (double g, double k, double eps = 1e-9)
{
    const double den = 1.0 + g * g + g * k;
    const double r = k < 2.0 ? std::sqrt ((1.0 + g * g - g * k) / den)
                             : (std::abs (1.0 - g * g) + g * std::sqrt (k * k - 4.0)) / den;
    const double lnR = std::log (r);
    if (! (lnR < 0.0))
        return std::numeric_limits<std::size_t>::max();

    const double n = std::ceil (1.25 * std::log (eps) / lnR);
    if (! (n < 1.0e15))
        return std::numeric_limits<std::size_t>::max();
    return static_cast<std::size_t> (n);
}

// m frequencies spaced evenly in log frequency from lo to hi, both ends included.
inline std::vector<double> logSpacedFreqs (double lo, double hi, int m)
{
    std::vector<double> f (static_cast<std::size_t> (m));
    for (int i = 0; i < m; ++i)
        f[static_cast<std::size_t> (i)] = lo * std::pow (hi / lo, m > 1 ? static_cast<double> (i) / (m - 1) : 0.0);
    if (m > 1)
        f.back() = hi;
    return f;
}

// Amplitude of the tone at w (radians per sample) in y[start..end): least-squares fit of
// a*cos(w n) + b*sin(w n), then sqrt(a*a + b*b). Sample index n is absolute.
inline double sineAmplitude (const std::vector<double>& y, double w, std::size_t start)
{
    double scc = 0.0, scs = 0.0, sss = 0.0, syc = 0.0, sys = 0.0;

    for (std::size_t n = start; n < y.size(); ++n)
    {
        const double c = std::cos (w * static_cast<double> (n));
        const double s = std::sin (w * static_cast<double> (n));
        scc += c * c;
        scs += c * s;
        sss += s * s;
        syc += y[n] * c;
        sys += y[n] * s;
    }

    const double det = scc * sss - scs * scs;
    const double a = (syc * sss - sys * scs) / det;
    const double b = (sys * scc - syc * scs) / det;
    return std::sqrt (a * a + b * b);
}

// Click metric: worst second difference of y relative to the second difference a clean
// sine at wIn (radians per sample) with the same peak would have. About 1 for a smooth
// modulated sine, far above 1 for a click. NaN for a silent output, so it cannot pass.
inline double smoothnessJ (const std::vector<double>& y, double wIn, std::size_t skip)
{
    double peak = 0.0, worst = 0.0;
    for (std::size_t n = skip; n < y.size(); ++n)
        peak = std::max (peak, std::abs (y[n]));
    if (! (peak > 0.0))
        return std::numeric_limits<double>::quiet_NaN();

    for (std::size_t n = std::max<std::size_t> (skip, 1); n + 1 < y.size(); ++n)
    {
        const double d2 = std::abs (y[n + 1] - 2.0 * y[n] + y[n - 1]);
        if (! std::isfinite (d2))
            return std::numeric_limits<double>::quiet_NaN();
        worst = std::max (worst, d2);
    }
    return worst / (peak * (2.0 - 2.0 * std::cos (wIn)));
}

inline std::vector<double> linearRampDb (double fromDb, double toDb, std::size_t n)
{
    std::vector<double> t (n);
    for (std::size_t i = 0; i < n; ++i)
        t[i] = fromDb + (toDb - fromDb) * static_cast<double> (i) / static_cast<double> (n > 1 ? n - 1 : 1);
    return t;
}

inline std::vector<double> lfoDb (double depthDb, double rateHz, double fs, std::size_t n)
{
    std::vector<double> t (n);
    for (std::size_t i = 0; i < n; ++i)
        t[i] = depthDb * std::sin (2.0 * std::numbers::pi * rateHz * static_cast<double> (i) / fs);
    return t;
}

// Uniform [-1, 1] noise from a seeded mt19937, so every run is reproducible.
inline std::vector<double> whiteNoise (std::size_t n, std::uint32_t seed)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> d (-1.0, 1.0);
    std::vector<double> x (n);
    for (double& v : x)
        v = d (rng);
    return x;
}

// One stdout line per threshold test, so every tolerance can be backed by a measured number.
inline void logCalibration (const char* testName, double worstError, double tolerance)
{
    const double margin = worstError > 0.0 ? tolerance / worstError : std::numeric_limits<double>::infinity();
    std::printf ("CALIBRATION %s worst=%.3e tol=%.3e margin=%.3g\n", testName, worstError, tolerance, margin);
    std::fflush (stdout);
}

// Worst error of a sweep. A non-finite error is remembered separately, because std::max
// drops NaN and a broken filter would then pass the threshold.
struct WorstError
{
    double value { 0.0 };
    bool allFinite { true };
    std::string where;

    void add (double err, const std::string& label)
    {
        if (! std::isfinite (err))
        {
            if (allFinite)
                where = label;
            allFinite = false;
            return;
        }

        if (err > value)
        {
            value = err;
            if (allFinite)
                where = label;
        }
    }
};

} // namespace sdeq::test
