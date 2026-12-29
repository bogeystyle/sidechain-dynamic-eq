#pragma once

#include <array>
#include <cstddef>

#include "dsp/Band.h"

namespace sdeq::dsp {

// What an external-keyed band does when no key is supplied.
// UseInternal keys it from the main input; NoReduction feeds it silence.
enum class NoKeyPolicy { UseInternal, NoReduction };

// Four dynamic EQ bands in series, index order 0..3. Audio stays in double between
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

    // Band enable/disable fade in ms (default 0 = hard switch). snapEnableFades() jumps every
    // band's fade to its target (the plugin calls it on the first control tick).
    void setEnableFadeMs (double ms) noexcept;
    void snapEnableFades() noexcept;

    // Chooses the band whose detector signal process() writes to its tap buffer (0..3; anything
    // else = none). Tapping never changes the audio output. It works on a disabled band too: only
    // that band's detector runs.
    void setTapBand (int band) noexcept;
    int tapBand() const noexcept { return tapBand_; }

    // In place on main. Contract:
    // 1. A band index is clamped to [0, kNumBands-1] by bandParams and band, and ignored when
    //    out of range by setBandParams.
    // 2. grTrace is null, or an array of kNumBands pointers; each is null or valid for
    //    numSamples floats. It receives the reduction of each band per sample (0 when disabled).
    // 3. key may be null. A null pointer among the first numKey key channels makes the whole
    //    key absent, and then the NoKeyPolicy applies.
    // 4. numMain and numKey are clamped to kMaxChannels.
    // 5. tap is null, or an array of kMaxChannels pointers valid for numSamples floats. It receives
    //    the tapped band's band-passed key (a mono key fills both channels) and is left alone when
    //    no band is tapped.
    // 6. Null main, numMain <= 0, numSamples <= 0 or a null main channel does nothing.
    void process (float* const* main, int numMain, const float* const* key, int numKey,
                  int numSamples, float* const* grTrace = nullptr, float* const* tap = nullptr) noexcept;

private:
    static constexpr std::size_t clampIndex (int i) noexcept
    {
        return static_cast<std::size_t> (i < 0 ? 0 : (i >= kNumBands ? kNumBands - 1 : i));
    }

    std::array<Band, kNumBands> bands_;
    NoKeyPolicy policy_ { NoKeyPolicy::UseInternal };
    int tapBand_ { -1 };
};

} // namespace sdeq::dsp
