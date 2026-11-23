#pragma once

namespace sdeq::dsp {

struct DetectorTuning
{
    double integrationCycles { 0.5 };
    double minIntegrationMs { 0.2 };
    double minBallisticCycles { 1.0 };
};

inline constexpr int kMaxKeyChannels = 2;
inline constexpr double kLevelFloorPower = 1e-12;
inline constexpr double kMeanSquareSnap = 1e-30;
inline constexpr double kLevelFloorDb = -120.0;

// RED stub: reads the level floor forever.
class LevelDetector
{
public:
    void prepare (double, double freqHz, double q, const DetectorTuning&) noexcept { freqHz_ = freqHz; q_ = q; }
    void setFrequency (double hz) noexcept { freqHz_ = hz; }
    void setQ (double q) noexcept { q_ = q; }
    void setTuning (const DetectorTuning&) noexcept {}
    void resetFilters() noexcept {}
    void reset() noexcept {}
    double step (const double*, int) noexcept { return kLevelFloorDb; }
    double levelDb() const noexcept { return kLevelFloorDb; }
    double meanSquare() const noexcept { return 0.0; }
    double bandOutput (int) const noexcept { return 0.0; }
    double frequencyHz() const noexcept { return freqHz_; }
    double q() const noexcept { return q_; }

private:
    double freqHz_ { 1000.0 };
    double q_ { 1.0 };
};

} // namespace sdeq::dsp
