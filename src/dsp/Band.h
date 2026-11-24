#pragma once

#include <array>

#include "dsp/Ballistics.h"
#include "dsp/GainComputer.h"
#include "dsp/LevelDetector.h"
#include "dsp/Svf.h"

namespace sdeq::dsp {

inline constexpr int kMaxAudioChannels = 2;

// One band's parameters. Plain values, so equality is a cheap "did anything change" test.
struct BandParams
{
    bool enabled { false };
    FilterType type { FilterType::Bell };
    double freqHz { 1000.0 };
    double q { 1.0 };
    double gainDb { 0.0 };
    double thresholdDb { -30.0 };
    double ratio { 4.0 };
    double maxCutDb { 6.0 };
    double attackMs { 10.0 };
    double releaseMs { 150.0 };
    bool externalKey { false };
    bool detectorFollowsBand { true };
    double detectorFreqHz { 1000.0 };

    bool operator== (const BandParams&) const = default;
};

// One dynamic EQ band: key -> band-pass detector -> gain computer -> ballistics -> the band's
// own audio SvfDesign. The caller feeds one key frame per sample through updateGain(), then
// runs the audio channels through processAudio().
// - setParams() with unchanged (sanitized) values is a no-op: state and arithmetic stay put.
// - All state advances only inside updateGain() and processAudio(), so any split of a signal
//   into blocks gives bit-identical output.
// - The enabled false -> true edge resets all band state; an externalKey change resets only
//   the detector band-pass states.
class Band
{
public:
    void prepare (double sampleRate) noexcept;
    void setParams (const BandParams& params) noexcept;
    void setTuning (const DetectorTuning& tuning) noexcept;
    void reset() noexcept;

    // One key frame (numKey channels, clamped to [0, kMaxKeyChannels]) in, current reduction
    // in dB out (>= 0). Also sets the audio gain to staticGainDb - reduction.
    double updateGain (const double* key, int numKey) noexcept;

    // Filters one audio sample with the current gain. A channel outside [0, kMaxAudioChannels)
    // returns x unchanged.
    double processAudio (int channel, double x) noexcept;

    const BandParams& params() const noexcept { return params_; }
    double levelDb() const noexcept { return detector_.levelDb(); }
    double reductionDb() const noexcept { return ballistics_.value(); }
    double detectorOutput (int channel) const noexcept { return detector_.bandOutput (channel); }
    const SvfCoeffs& audioCoeffs() const noexcept { return audio_.coeffs(); }
    double detectorHz() const noexcept { return detector_.frequencyHz(); }

private:
    double sampleRate_ { 48000.0 };
    BandParams params_;
    DetectorTuning tuning_;
    LevelDetector detector_;
    Ballistics ballistics_;
    SvfDesign audio_;
    std::array<SvfState, kMaxAudioChannels> audioState_ {};

    void updateBallistics() noexcept;
};

} // namespace sdeq::dsp
