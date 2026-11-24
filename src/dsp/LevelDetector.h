#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "dsp/Ballistics.h"
#include "dsp/Svf.h"

namespace sdeq::dsp {

struct DetectorTuning
{
    double integrationCycles { 0.5 };  // mean-square time constant, in detector cycles
    double minIntegrationMs { 0.2 };   // lower bound on that time constant
    double minBallisticCycles { 1.0 }; // floor on attack and release, in detector cycles

    bool operator== (const DetectorTuning&) const = default;
};

inline constexpr int kMaxKeyChannels = 2;
inline constexpr double kLevelFloorPower = 1e-12;
inline constexpr double kMeanSquareSnap = 1e-30;
inline constexpr double kLevelFloorDb = -120.0;

// Band-pass key level in dB (D-06, D-07). Each key channel runs through the same band-pass
// (BandPass SvfDesign, 0 dB peak, Q = the band Q); p is the mean of y^2 over the key channels,
// a one-pole average ms of p smooths it, and the level is 10*log10(2*ms), so a sine of
// amplitude A reads 20*log10(A). Silence reads kLevelFloorDb.
class LevelDetector
{
public:
    void prepare (double sampleRate, double freqHz, double q, const DetectorTuning& tuning) noexcept
    {
        tuning_ = tuning;
        bp_.setup (FilterType::BandPass, sampleRate, freqHz, q, 0.0);
        updateIntegration();
        reset();
    }

    void setFrequency (double hz) noexcept
    {
        bp_.setFrequency (hz);
        updateIntegration();
    }

    void setQ (double q) noexcept { bp_.setQ (q); }

    void setTuning (const DetectorTuning& tuning) noexcept
    {
        tuning_ = tuning;
        updateIntegration();
    }

    // Band-pass states and last outputs only; the level estimate keeps running.
    void resetFilters() noexcept
    {
        states_.fill (SvfState {});
        outputs_.fill (0.0);
    }

    void reset() noexcept
    {
        resetFilters();
        ms_ = 0.0;
        levelDb_ = kLevelFloorDb;
    }

    // One key frame: numKey channels (clamped to [0, kMaxKeyChannels]); a null key or numKey 0
    // reads as silence (p = 0) without advancing the band-pass states.
    double step (const double* key, int numKey) noexcept
    {
        const std::size_t used = key != nullptr ? static_cast<std::size_t> (std::clamp (numKey, 0, kMaxKeyChannels)) : 0;
        double p = 0.0;

        for (std::size_t c = 0; c < used; ++c)
        {
            const double y = tick (bp_.coeffs(), states_[c], key[c]);
            outputs_[c] = y;
            // Square in its own statement: a fused multiply-add here would round the channels
            // differently and make the sum depend on channel order.
            const double square = y * y;
            p += square;
        }
        for (std::size_t c = used; c < outputs_.size(); ++c)
            outputs_[c] = 0.0;

        if (used > 0)
            p /= static_cast<double> (used);

        // Only a key beyond 1e154 can overflow y*y; this keeps even that from latching ms.
        if (! std::isfinite (p))
            p = 0.0;

        ms_ = p + aMs_ * (ms_ - p);
        if (! (ms_ >= kMeanSquareSnap))
            ms_ = 0.0;

        levelDb_ = 10.0 * std::log10 (std::max (2.0 * ms_, kLevelFloorPower));
        return levelDb_;
    }

    double levelDb() const noexcept { return levelDb_; }
    double meanSquare() const noexcept { return ms_; }

    // Last band-pass output of a key channel; 0 for a channel outside [0, kMaxKeyChannels).
    double bandOutput (int channel) const noexcept
    {
        if (channel < 0 || channel >= kMaxKeyChannels)
            return 0.0;
        return outputs_[static_cast<std::size_t> (channel)];
    }

    double frequencyHz() const noexcept { return bp_.freqHz(); }
    double q() const noexcept { return bp_.q(); }

private:
    SvfDesign bp_;
    DetectorTuning tuning_;
    std::array<SvfState, kMaxKeyChannels> states_ {};
    std::array<double, kMaxKeyChannels> outputs_ {};
    double aMs_ { 0.0 };
    double ms_ { 0.0 };
    double levelDb_ { kLevelFloorDb };

    // tau = max(integrationCycles / f_det, minIntegrationMs), from the clamped detector design.
    void updateIntegration() noexcept
    {
        const double cycles = std::isfinite (tuning_.integrationCycles) && tuning_.integrationCycles > 0.0 ? tuning_.integrationCycles : 0.0;
        const double minSec = std::isfinite (tuning_.minIntegrationMs) && tuning_.minIntegrationMs > 0.0 ? tuning_.minIntegrationMs * 1e-3 : 0.0;
        aMs_ = onePoleCoef (std::max (cycles / bp_.freqHz(), minSec), bp_.sampleRate());
    }
};

} // namespace sdeq::dsp
