#pragma once

#include <algorithm>
#include <cmath>

namespace sdeq::dsp {

// Below this the reduction snaps to exact 0, so a released band reaches unity gain in finite
// time and never leaves denormals behind (D-08).
inline constexpr double kReductionSnapDb = 1e-6;

// One-pole coefficient for a time constant: exp(-1 / max(tau * fs, 1)). A non-finite tau counts
// as 0, so the result stays a valid coefficient in (0, 1).
inline double onePoleCoef (double tauSec, double sampleRate) noexcept
{
    const double samples = (std::isfinite (tauSec) ? tauSec : 0.0) * sampleRate;
    return std::exp (-1.0 / (samples > 1.0 ? samples : 1.0));
}

// User time in ms, floored at minCycles detector cycles (D-09): below one detector cycle the
// gain would follow the detector's own ripple. A non-finite or negative userMs counts as 0, and
// an unusable detector frequency or cycle count gives no floor.
inline double flooredTauSec (double userMs, double detectorHz, double minCycles) noexcept
{
    const double userSec = std::isfinite (userMs) && userMs > 0.0 ? userMs * 1e-3 : 0.0;
    const bool floorUsable = std::isfinite (minCycles) && minCycles > 0.0 && std::isfinite (detectorHz) && detectorHz > 0.0;
    const double floorSec = floorUsable ? minCycles / detectorHz : 0.0;
    return std::max (userSec, floorSec);
}

// Smooth-branching one-pole on the gain reduction in dB, run after the gain computer (D-08):
// r = target + a * (r - target), with a the attack coefficient while the target is above r and
// the release coefficient otherwise. A tie (target == r) takes the release branch and leaves r
// unchanged. While the target is 0, r below kReductionSnapDb snaps to exact 0; non-finite r
// always does.
class Ballistics
{
public:
    void setCoefficients (double attackCoef, double releaseCoef) noexcept
    {
        attack_ = attackCoef;
        release_ = releaseCoef;
    }

    // A non-finite or negative target counts as 0, so bad input can only release the gain.
    double step (double targetDb) noexcept
    {
        const double target = std::isfinite (targetDb) && targetDb > 0.0 ? targetDb : 0.0;
        const double a = target > r_ ? attack_ : release_;
        r_ = target + a * (r_ - target);
        // Snap only on the way to rest: while attacking toward a tiny positive target the first
        // steps are below the threshold and must not be reset.
        if (! std::isfinite (r_) || (target == 0.0 && r_ < kReductionSnapDb) || r_ < 0.0)
            r_ = 0.0;
        return r_;
    }

    double value() const noexcept { return r_; }
    void reset() noexcept { r_ = 0.0; }

private:
    double attack_ { 0.0 };
    double release_ { 0.0 };
    double r_ { 0.0 };
};

} // namespace sdeq::dsp
