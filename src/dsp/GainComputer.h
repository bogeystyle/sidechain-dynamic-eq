#pragma once

#include <algorithm>
#include <cmath>

namespace sdeq::dsp {

// Fixed soft-knee width in dB (not a parameter) and the engine's parameter limits (D-10).
inline constexpr double kKneeDb = 6.0;
inline constexpr double kMaxRatio = 100.0;
inline constexpr double kMaxCutLimitDb = 48.0;
inline constexpr double kMaxTimeMs = 10000.0;       // attack/release engine ceiling
inline constexpr double kMinThresholdDb = -100.0;   // keeps the knee start above the -120 dB detector floor
inline constexpr double kMaxThresholdDb = 24.0;

// Cut-only gain computer with a quadratic soft knee (Giannoulis, Massberg, Reiss). Returns the
// gain reduction in dB, always >= 0 and never above the sanitized max cut. With s = 1 - 1/ratio,
// over = level - threshold and knee width W:
//   2*over <= -W         -> 0
//   -W < 2*over < W      -> s * (over + W/2)^2 / (2W)
//   2*over >= W          -> s * over
// A knee of 0 (or less, or non-finite) is a hard knee, and the only division by W sits in the
// branch that needs W > 0. Sanitizing, in order: a non-finite level or threshold gives 0;
// ratio is clamped to [1, kMaxRatio] (non-finite gives 1); max cut is clamped to
// [0, kMaxCutLimitDb] (non-finite gives 0); the max cut cap is applied last.
inline double reductionDb (double levelDb, double thresholdDb, double ratio, double kneeDb, double maxCutDb) noexcept
{
    if (! std::isfinite (levelDb))
        return 0.0;

    const double over = levelDb - thresholdDb;
    if (! std::isfinite (over))
        return 0.0;

    const double ratioSane = std::isfinite (ratio) ? std::clamp (ratio, 1.0, kMaxRatio) : 1.0;
    const double maxCut = std::isfinite (maxCutDb) ? std::clamp (maxCutDb, 0.0, kMaxCutLimitDb) : 0.0;
    const double width = std::isfinite (kneeDb) && kneeDb > 0.0 ? kneeDb : 0.0;
    const double s = 1.0 - 1.0 / ratioSane;

    double r = 0.0;
    if (2.0 * over <= -width)
    {
        r = 0.0;
    }
    else if (2.0 * over < width)
    {
        const double x = over + 0.5 * width;
        r = s * x * x / (2.0 * width);
    }
    else
    {
        r = s * over;
    }

    return std::min (r, maxCut);
}

} // namespace sdeq::dsp
