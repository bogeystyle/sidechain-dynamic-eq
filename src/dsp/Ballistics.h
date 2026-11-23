#pragma once

namespace sdeq::dsp {

inline constexpr double kReductionSnapDb = 1e-6;

// RED stubs.
inline double onePoleCoef (double, double) noexcept { return 0.0; }
inline double flooredTauSec (double, double, double) noexcept { return 0.0; }

class Ballistics
{
public:
    void setCoefficients (double, double) noexcept {}
    double step (double) noexcept { return 0.0; }
    double value() const noexcept { return 0.0; }
    void reset() noexcept {}
};

} // namespace sdeq::dsp
