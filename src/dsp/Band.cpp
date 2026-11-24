#include "dsp/Band.h"

#include <algorithm>
#include <cmath>

namespace sdeq::dsp {

namespace {

double keepFinite (double candidate, double previous) noexcept
{
    return std::isfinite (candidate) ? candidate : previous;
}

// A non-finite numeric field keeps its previous value (D-01 style); ratio, max cut and the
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

// A non-finite field keeps its previous value (D-01 style); the detector and ballistics floors
// handle the rest of the range.
DetectorTuning sanitizeTuning (DetectorTuning t, const DetectorTuning& d) noexcept
{
    t.integrationCycles = keepFinite (t.integrationCycles, d.integrationCycles);
    t.minIntegrationMs = keepFinite (t.minIntegrationMs, d.minIntegrationMs);
    t.minBallisticCycles = keepFinite (t.minBallisticCycles, d.minBallisticCycles);
    return t;
}

// D-06: the detector listens at the band frequency, or at its own when it does not follow.
double detectorFreqFor (const BandParams& p) noexcept
{
    return p.detectorFollowsBand ? p.freqHz : p.detectorFreqHz;
}

} // namespace

void Band::prepare (double sampleRate) noexcept
{
    if (std::isfinite (sampleRate) && sampleRate > 0.0)
        sampleRate_ = sampleRate;

    audio_.setup (params_.type, sampleRate_, params_.freqHz, params_.q, params_.gainDb);
    detector_.prepare (sampleRate_, detectorFreqFor (params_), params_.q, tuning_);
    updateBallistics();
    reset();
}

void Band::setParams (const BandParams& requested) noexcept
{
    const BandParams p = sanitize (requested, params_);
    if (p == params_)
        return; // D-18: nothing changed, so state and arithmetic stay exactly as they are

    const bool becameEnabled = p.enabled && ! params_.enabled;
    const bool keyRouteChanged = p.externalKey != params_.externalKey;
    params_ = p;

    // D-11: a redesign re-applies the static gain minus the current reduction.
    audio_.setup (p.type, sampleRate_, p.freqHz, p.q, p.gainDb - ballistics_.value());
    detector_.setFrequency (detectorFreqFor (p));
    detector_.setQ (p.q);
    updateBallistics();

    if (becameEnabled)
        reset();
    else if (keyRouteChanged)
        detector_.resetFilters();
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
    audioState_.fill (SvfState {});
    detector_.reset();
    ballistics_.reset();
    audio_.setGainDb (params_.gainDb);
}

double Band::updateGain (const double* key, int numKey) noexcept
{
    const double level = detector_.step (key, numKey);
    // Qualified: inside Band, the plain name finds the reductionDb() accessor.
    const double target = sdeq::dsp::reductionDb (level, params_.thresholdDb, params_.ratio, kKneeDb, params_.maxCutDb);
    const double r = ballistics_.step (target);
    audio_.setGainDb (params_.gainDb - r); // D-04, D-11: every sample
    return r;
}

double Band::processAudio (int channel, double x) noexcept
{
    if (channel < 0 || channel >= kMaxAudioChannels)
        return x;
    return tick (audio_.coeffs(), audioState_[static_cast<std::size_t> (channel)], x);
}

// D-09: attack and release are time constants, floored at minBallisticCycles detector cycles.
void Band::updateBallistics() noexcept
{
    const double detHz = detector_.frequencyHz();
    ballistics_.setCoefficients (
        onePoleCoef (flooredTauSec (params_.attackMs, detHz, tuning_.minBallisticCycles), sampleRate_),
        onePoleCoef (flooredTauSec (params_.releaseMs, detHz, tuning_.minBallisticCycles), sampleRate_));
}

} // namespace sdeq::dsp
