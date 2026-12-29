#include "dsp/Band.h"

#include <algorithm>
#include <cmath>

namespace sdeq::dsp {

namespace {

double keepFinite (double candidate, double previous) noexcept
{
    return std::isfinite (candidate) ? candidate : previous;
}

// A non-finite numeric field keeps its previous value; ratio, max cut and the
// times are clamped to their engine ranges. Frequency, Q and gain are clamped by SvfDesign.
BandParams sanitize (BandParams p, const BandParams& previous) noexcept
{
    p.freqHz = keepFinite (p.freqHz, previous.freqHz);
    p.q = keepFinite (p.q, previous.q);
    p.gainDb = keepFinite (p.gainDb, previous.gainDb);
    p.thresholdDb = std::clamp (keepFinite (p.thresholdDb, previous.thresholdDb), kMinThresholdDb, kMaxThresholdDb);
    p.ratio = std::clamp (keepFinite (p.ratio, previous.ratio), 1.0, kMaxRatio);
    p.maxCutDb = std::clamp (keepFinite (p.maxCutDb, previous.maxCutDb), 0.0, kMaxCutLimitDb);
    p.attackMs = std::clamp (keepFinite (p.attackMs, previous.attackMs), 0.0, kMaxTimeMs);
    p.releaseMs = std::clamp (keepFinite (p.releaseMs, previous.releaseMs), 0.0, kMaxTimeMs);
    p.detectorFreqHz = keepFinite (p.detectorFreqHz, previous.detectorFreqHz);
    return p;
}

// A non-finite field keeps its previous value; the detector and ballistics floors
// handle the rest of the range.
DetectorTuning sanitizeTuning (DetectorTuning t, const DetectorTuning& d) noexcept
{
    t.integrationCycles = keepFinite (t.integrationCycles, d.integrationCycles);
    t.minIntegrationMs = keepFinite (t.minIntegrationMs, d.minIntegrationMs);
    t.minBallisticCycles = keepFinite (t.minBallisticCycles, d.minBallisticCycles);
    return t;
}

// The detector listens at the band frequency, or at its own when it does not follow.
double detectorFreqFor (const BandParams& p) noexcept
{
    return p.detectorFollowsBand ? p.freqHz : p.detectorFreqHz;
}

} // namespace

void Band::prepare (double sampleRate) noexcept
{
    if (std::isfinite (sampleRate) && sampleRate > 0.0)
        sampleRate_ = sampleRate;

    mix_ = params_.enabled ? 1.0 : 0.0;
    updateMixStep();
    audio_.setup (params_.type, sampleRate_, params_.freqHz, params_.q, params_.gainDb);
    detector_.prepare (sampleRate_, detectorFreqFor (params_), params_.q, tuning_);
    updateBallistics();
    reset();
}

void Band::setParams (const BandParams& requested) noexcept
{
    const BandParams p = sanitize (requested, params_);
    if (p == params_)
        return; // Nothing changed, so state and arithmetic stay exactly as they are

    // Only a band that was completely off is reset when it turns on.
    const bool becameEnabled = p.enabled && ! params_.enabled && mix_ == 0.0;
    const bool keyRouteChanged = p.externalKey != params_.externalKey;
    params_ = p;
    if (std::isinf (mixStep_))
        mix_ = p.enabled ? 1.0 : 0.0; // no fade: a hard switch

    // A redesign re-applies the static gain minus the current reduction.
    audio_.setup (p.type, sampleRate_, p.freqHz, p.q, fadedGainDb (ballistics_.value()));
    detector_.setFrequency (detectorFreqFor (p));
    detector_.setQ (p.q);
    updateBallistics();

    // While someone listens to the detector it keeps running, because a cleared filter would be
    // heard as a click.
    if (becameEnabled)
        resetAudio();
    if (! monitored_)
    {
        if (becameEnabled)
            detector_.reset();
        else if (keyRouteChanged)
            detector_.resetFilters();
    }
}

void Band::setTuning (const DetectorTuning& tuning) noexcept
{
    const DetectorTuning t = sanitizeTuning (tuning, tuning_);
    if (t == tuning_)
        return; // nothing changed: skip the exp work, state stays put
    tuning_ = t;
    detector_.setTuning (t);
    updateBallistics();
}

void Band::reset() noexcept
{
    detector_.reset();
    resetAudio();
}

void Band::resetAudio() noexcept
{
    audioState_.fill (SvfState {});
    ballistics_.reset();
    audio_.setGainDb (mix_ * params_.gainDb);
}

void Band::updateMixStep() noexcept
{
    mixStep_ = fadeMs_ > 0.0 ? 1.0 / (fadeMs_ * 1e-3 * sampleRate_) : std::numeric_limits<double>::infinity();
}

void Band::setEnableFadeMs (double ms) noexcept
{
    fadeMs_ = std::isfinite (ms) ? std::clamp (ms, 0.0, 100.0) : 0.0;
    updateMixStep();
    if (std::isinf (mixStep_))
        snapEnableFade();
}

void Band::snapEnableFade() noexcept
{
    mix_ = params_.enabled ? 1.0 : 0.0;
    audio_.setGainDb (fadedGainDb (ballistics_.value()));
}

void Band::setMonitored (bool monitored) noexcept
{
    if (monitored && ! monitored_ && ! active())
        detector_.reset();
    monitored_ = monitored;
}

double Band::updateGain (const double* key, int numKey) noexcept
{
    const double level = detector_.step (key, numKey);
    // Qualified: inside Band, the plain name finds the reductionDb() accessor.
    const double target = sdeq::dsp::reductionDb (level, params_.thresholdDb, params_.ratio, kKneeDb, params_.maxCutDb);
    const double r = ballistics_.step (target);
    if (params_.enabled)
    {
        const double up = mix_ + mixStep_;
        mix_ = up >= 1.0 - 1e-9 ? 1.0 : up;
    }
    else
    {
        const double down = mix_ - mixStep_;
        mix_ = down <= 1e-9 ? 0.0 : down;
    }
    audio_.setGainDb (fadedGainDb (r)); // Every sample
    return r;
}

double Band::processAudio (int channel, double x) noexcept
{
    if (channel < 0 || channel >= kMaxAudioChannels)
        return x;
    return tick (audio_.coeffs(), audioState_[static_cast<std::size_t> (channel)], x);
}

// Attack and release are time constants, floored at minBallisticCycles detector cycles.
void Band::updateBallistics() noexcept
{
    const double detHz = detector_.frequencyHz();
    ballistics_.setCoefficients (
        onePoleCoef (flooredTauSec (params_.attackMs, detHz, tuning_.minBallisticCycles), sampleRate_),
        onePoleCoef (flooredTauSec (params_.releaseMs, detHz, tuning_.minBallisticCycles), sampleRate_));
}

} // namespace sdeq::dsp
