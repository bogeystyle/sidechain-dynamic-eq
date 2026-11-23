#pragma once

// Independent oracles for the dynamics tests. This header includes only dsp_test_utils.h and
// never a dsp/ header, so an oracle cannot call the code it judges.

#include "dsp_test_utils.h"

namespace sdeq::test {

// Static soft-knee curve in the textbook output-level form (Giannoulis, Massberg, Reiss):
// output level y = L below the knee, L + (1/R - 1) (L - T + W/2)^2 / (2W) inside it and
// T + (L - T)/R above it. The reduction is L - y, capped at maxCutDb. A knee of 0 or less
// takes a separate hard-knee branch with no division, so L = T gives 0 and never 0/0.
// Deliberately a different arithmetic form from the library's s * (L - T + W/2)^2 / (2W).
inline double softKneeOracleDb (double levelDb, double thrDb, double ratio, double kneeDb, double maxCutDb)
{
    const double over = levelDb - thrDb;
    double outDb = levelDb;

    if (kneeDb > 0.0)
    {
        if (2.0 * over > kneeDb)
            outDb = thrDb + over / ratio;
        else if (2.0 * over >= -kneeDb)
        {
            const double x = over + kneeDb / 2.0;
            outDb = levelDb + (1.0 / ratio - 1.0) * x * x / (2.0 * kneeDb);
        }
    }
    else if (over > 0.0)
    {
        outDb = thrDb + over / ratio;
    }

    return std::min (levelDb - outDb, maxCutDb);
}

// Steady-state gain reduction a band should settle at for a sine of amplitude amp at toneHz:
// the tone level seen through an RBJ cookbook band-pass at (detHz, detQ), then the oracle
// curve with the fixed 6 dB knee.
inline double expectedGrDb (double fs, double toneHz, double amp, double detHz, double detQ,
                            double thrDb, double ratio, double maxCutDb)
{
    const Biquad bp = cookbookDesign (CookbookType::BandPass0dB, fs, detHz, detQ, 0.0);
    const double levelDb = 20.0 * std::log10 (amp) + cookbookMagnitudeDb (bp, fs, toneHz);
    return softKneeOracleDb (levelDb, thrDb, ratio, 6.0, maxCutDb);
}

// Fractional sample index, relative to start, of the first crossing of level at or after start,
// by linear interpolation between the two bracketing samples. Rising: y goes from below the
// level to at or above it; falling: from above to at or below. A trace already past the level
// at start crosses at 0. NaN when there is no crossing, so a missing crossing cannot pass.
inline double crossingTime (const std::vector<double>& y, std::size_t start, double level, bool rising)
{
    for (std::size_t i = start; i < y.size(); ++i)
    {
        const bool reached = rising ? y[i] >= level : y[i] <= level;
        if (! reached)
            continue;

        if (i == start)
            return 0.0;

        // y[i - 1] is strictly on the far side of the level, so the denominator is never 0.
        const double frac = (level - y[i - 1]) / (y[i] - y[i - 1]);
        return static_cast<double> (i - 1 - start) + frac;
    }
    return std::numeric_limits<double>::quiet_NaN();
}

// Sine with an optional raised-cosine fade-in over the first fadeSamples (0 = none).
inline std::vector<double> toneWithFade (double freqHz, double amp, double fs, std::size_t n, std::size_t fadeSamples)
{
    std::vector<double> x (n);
    for (std::size_t i = 0; i < n; ++i)
    {
        double g = 1.0;
        if (i < fadeSamples)
            g = 0.5 * (1.0 - std::cos (std::numbers::pi * static_cast<double> (i) / static_cast<double> (fadeSamples)));
        x[i] = g * amp * std::sin (2.0 * std::numbers::pi * freqHz * static_cast<double> (i) / fs);
    }
    return x;
}

// Sample count of the longest whole-period averaging window, M = round(k fs / f) for the largest
// integer k >= 1 with k fs / f <= maxSeconds fs, so the 2f ripple of a mean-square averages out.
inline std::size_t wholePeriodWindow (double fs, double freqHz, double maxSeconds)
{
    const double period = fs / freqHz;
    const double k = std::max (1.0, std::floor (maxSeconds * fs / period));
    return static_cast<std::size_t> (std::llround (k * period));
}

// Peak gain-reduction ripple of a steady in-band tone at a detector tuned to it (D-20).
// The mean-square ripple sits at 2f; the detector one-pole has tau = 0.5/f, so at 2f its gain is
// h = 1/sqrt(1 + (2 pi 2f tau)^2) = 1/sqrt(1 + (2 pi)^2) = 0.157. ms ~ (A^2/2)(1 - h cos), so the
// level swings 10 log10(1 + h) = +0.63 dB and 10 log10(1 - h) = -0.74 dB; the larger, 0.74 dB, is
// taken as the peak. Above the knee the reduction slope is 1 - 1/ratio, so the ripple on the
// reduction is slope * 0.74 dB. Clamping a sinusoid centred on the cap lowers its mean by A/pi.
inline double reductionRippleDb (double ratio)
{
    const double h = 1.0 / std::sqrt (1.0 + std::pow (2.0 * std::numbers::pi, 2.0));
    return (1.0 - 1.0 / ratio) * std::abs (10.0 * std::log10 (1.0 - h));
}

// Total harmonic distortion of y at f0: harmonics 2..5 over the fundamental, in dB, from
// least-squares sine amplitudes over y[start..end).
inline double thdDb (const std::vector<double>& y, double f0, double fs, std::size_t start)
{
    const double a1 = sineAmplitude (y, 2.0 * std::numbers::pi * f0 / fs, start);
    double harm = 0.0;
    for (int k = 2; k <= 5; ++k)
    {
        const double a = sineAmplitude (y, 2.0 * std::numbers::pi * k * f0 / fs, start);
        harm += a * a;
    }
    return 20.0 * std::log10 (std::sqrt (harm) / a1);
}

// Block partitions of a total sample count. fixedPartition: blocks of blockSize, last one trimmed.
inline std::vector<int> fixedPartition (std::size_t total, int blockSize)
{
    std::vector<int> parts;
    for (std::size_t done = 0; done < total;)
    {
        const std::size_t len = std::min (total - done, static_cast<std::size_t> (blockSize));
        parts.push_back (static_cast<int> (len));
        done += len;
    }
    return parts;
}

// Random block sizes: one block in eight is zero-length, the rest uniform in [1, maxBlock]
// (a plain uniform draw over [0, maxBlock] would almost never hit 0). The last block is trimmed
// so the sum is exact. Same seed gives the same partition.
inline std::vector<int> randomPartition (std::size_t total, std::uint32_t seed, int maxBlock)
{
    std::mt19937 rng (seed);
    std::uniform_int_distribution<int> d (1, maxBlock);
    std::uniform_int_distribution<int> zero (0, 7);
    std::vector<int> parts;
    for (std::size_t done = 0; done < total;)
    {
        const int draw = zero (rng) == 0 ? 0 : d (rng);
        const std::size_t len = std::min (total - done, static_cast<std::size_t> (draw));
        parts.push_back (static_cast<int> (len));
        done += len;
    }
    return parts;
}

} // namespace sdeq::test
