#pragma once

namespace sdeq::dsp {

inline constexpr double kKneeDb = 6.0;
inline constexpr double kMaxRatio = 100.0;
inline constexpr double kMaxCutLimitDb = 48.0;

// RED stub: no reduction yet.
inline double reductionDb (double, double, double, double, double) noexcept { return 0.0; }

} // namespace sdeq::dsp
