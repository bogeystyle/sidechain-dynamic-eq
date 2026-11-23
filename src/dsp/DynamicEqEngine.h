#pragma once

#include <array>

#include "dsp/Band.h"

namespace sdeq::dsp {

// What an external-keyed band does when no key is supplied (D-13).
// UseInternal keys it from the main input; NoReduction feeds it silence.
enum class NoKeyPolicy { UseInternal, NoReduction };

// Four dynamic EQ bands in series, index order 0..3 (D-12). Audio stays in double between
// bands; only the buffer I/O is float. The internal key is the main frame read before any
// band touches it. A disabled band is skipped entirely. One per-sample loop and no scratch
// buffers, so any split of a signal into blocks gives bit-identical output.
class DynamicEqEngine
{
public:
    static constexpr int kNumBands = 4;
    static constexpr int kMaxChannels = 2;

    void prepare (double sampleRate) noexcept;
    void setBandParams (int band, const BandParams& params) noexcept;
    const BandParams& bandParams (int band) const noexcept { return bands_[clampIndex (band)].params(); }
    const Band& band (int index) const noexcept { return bands_[clampIndex (index)]; }

    void setNoKeyPolicy (NoKeyPolicy policy) noexcept { policy_ = policy; }
    NoKeyPolicy noKeyPolicy() const noexcept { return policy_; }
    void setDetectorTuning (const DetectorTuning& tuning) noexcept;
    void reset() noexcept;

    // In place on main (up to 2 channels). key may be null / empty (see NoKeyPolicy).
    // grTrace, when non-null, receives the reduction of each band per sample (0 when disabled).
    // Invalid calls (null main, numSamples <= 0, numMain <= 0, null main channel) do nothing.
    void process (float* const* main, int numMain, const float* const* key, int numKey,
                  int numSamples, float* const* grTrace = nullptr) noexcept;

private:
    static constexpr std::size_t clampIndex (int i) noexcept
    {
        return static_cast<std::size_t> (i < 0 ? 0 : (i >= kNumBands ? kNumBands - 1 : i));
    }

    std::array<Band, kNumBands> bands_;
    NoKeyPolicy policy_ { NoKeyPolicy::UseInternal };
    double sampleRate_ { 48000.0 };
};

} // namespace sdeq::dsp
