#include "plugin/PluginProcessor.h"

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>

#include "plugin/LayoutRules.h"
#include "plugin/MonitorMix.h"
#include "plugin/ParamMap.h"
#include "plugin/editor/PluginEditor.h"
#include "plugin/ParameterLayout.h"
#include "plugin/PluginState.h"

#include <os/log.h>

// The processor's fixed two-entry pointer arrays, the engine and the layout rules must
// agree on channel and band counts.
static_assert (sdeq::dsp::DynamicEqEngine::kMaxChannels == 2
                   && sdeq::dsp::kMaxAudioChannels == sdeq::dsp::DynamicEqEngine::kMaxChannels
                   && sdeq::dsp::kMaxKeyChannels == sdeq::dsp::DynamicEqEngine::kMaxChannels,
               "engine channel limits and the processor's pointer arrays must agree");
static_assert (sdeq::params::kNumBands == sdeq::dsp::DynamicEqEngine::kNumBands,
               "parameter layout and engine must agree on the band count");

SidechainEQAudioProcessor::SidechainEQAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(),
                                      SDEQ_SIDECHAIN_DEFAULT_ON != 0)),
      apvts_ (*this, nullptr, juce::Identifier ("SidechainEQ"), sdeq::params::createParameterLayout())
{
    namespace ids = sdeq::params;

    // The only place parameters are looked up by ID; the audio thread uses these pointers.
    const auto raw = [this] (const juce::String& id)
    {
        auto* atomic = apvts_.getRawParameterValue (id);
        jassert (atomic != nullptr);
        return atomic;
    };

    monitorParam_ = raw (ids::toJuceString (ids::kMonitor));
    outputGainParam_ = raw (ids::toJuceString (ids::kOutputGain));
    bypassParam_ = raw (ids::toJuceString (ids::kBypass));
    bypassParameter_ = dynamic_cast<juce::AudioParameterBool*> (apvts_.getParameter (ids::toJuceString (ids::kBypass)));
    jassert (bypassParameter_ != nullptr);

    for (int band = 0; band < ids::kNumBands; ++band)
    {
        auto& a = bandAtomics_[static_cast<std::size_t> (band)];
        a.on = raw (ids::bandParamId (band, ids::kOn));
        a.type = raw (ids::bandParamId (band, ids::kType));
        a.freq = raw (ids::bandParamId (band, ids::kFreq));
        a.q = raw (ids::bandParamId (band, ids::kQ));
        a.gain = raw (ids::bandParamId (band, ids::kGain));
        a.thresh = raw (ids::bandParamId (band, ids::kThresh));
        a.ratio = raw (ids::bandParamId (band, ids::kRatio));
        a.maxCut = raw (ids::bandParamId (band, ids::kMaxCut));
        a.attack = raw (ids::bandParamId (band, ids::kAttack));
        a.release = raw (ids::bandParamId (band, ids::kRelease));
        a.key = raw (ids::bandParamId (band, ids::kKey));
        a.detFollow = raw (ids::bandParamId (band, ids::kDetFollow));
        a.detFreq = raw (ids::bandParamId (band, ids::kDetFreq));
    }
}

void SidechainEQAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    if (! (sampleRate > 0.0 && std::isfinite (sampleRate)))
        sampleRate = 48000.0;

    const auto* scBus = getBus (true, 1);
    const int sc = (scBus != nullptr && scBus->isEnabled()) ? scBus->getNumberOfChannels() : 0;
    os_log (OS_LOG_DEFAULT, "SDEQ sr=%.0f block=%d mainIn=%d mainOut=%d sc=%d offline=%d",
            sampleRate, samplesPerBlock, getTotalNumInputChannels() - sc,
            getTotalNumOutputChannels(), sc, isNonRealtime() ? 1 : 0);

    engine_.setEnableFadeMs (5.0); // Band on/off fades over 5 ms
    engine_.prepare (sampleRate);
    // An external-keyed band with no key feeds from the main signal (what Logic's
    // Side Chain = None gives). Not a user parameter in v1.
    engine_.setNoKeyPolicy (sdeq::dsp::NoKeyPolicy::UseInternal);
    tickPhase_ = 0;

    for (auto& b : bandSmoothers_)
    {
        b.freq.prepare (sampleRate, kControlInterval, 0.020, sdeq::ControlSmoother::Mode::Log);
        b.q.prepare (sampleRate, kControlInterval, 0.020, sdeq::ControlSmoother::Mode::Log);
        b.gain.prepare (sampleRate, kControlInterval, 0.020, sdeq::ControlSmoother::Mode::Linear);
        b.thresh.prepare (sampleRate, kControlInterval, 0.020, sdeq::ControlSmoother::Mode::Linear);
        b.ratio.prepare (sampleRate, kControlInterval, 0.020, sdeq::ControlSmoother::Mode::Linear);
        b.maxCut.prepare (sampleRate, kControlInterval, 0.020, sdeq::ControlSmoother::Mode::Linear);
    }
    outputGainSmoother_.prepare (sampleRate, 1, 0.020, sdeq::ControlSmoother::Mode::Linear);
    bypassRamp_ = 1.0 / (0.010 * sampleRate);
    listen_.prepare (sampleRate);
    snapOnNextTick_ = true;
}

void SidechainEQAudioProcessor::reset()
{
    keyProbe_->noteReset();
    engine_.reset();
}

void SidechainEQAudioProcessor::updateGlobalTargets (bool snap) noexcept
{
    const double gain = std::pow (10.0, static_cast<double> (outputGainParam_->load (std::memory_order_relaxed)) / 20.0);
    bypassTarget_ = bypassParam_->load (std::memory_order_relaxed) >= 0.5f ? 1.0 : 0.0;
    if (snap)
    {
        outputGainSmoother_.reset (gain);
        bypassMix_ = bypassTarget_;
    }
    else
    {
        outputGainSmoother_.setTarget (gain);
    }
}

void SidechainEQAudioProcessor::updateListen (bool snap) noexcept
{
    // An offline render (a bounce) always gets the normal sound.
    const auto request = isNonRealtime() ? sdeq::ListenTarget::Off : listenTarget();
    if (snap)
        listen_.snap (request);
    else
        listen_.tick (request);
    engine_.setTapBand (sdeq::tapBandFor (listen_.source()));
}

void SidechainEQAudioProcessor::collectMeters (sdeq::MeterValues& peaks) const noexcept
{
    for (int b = 0; b < sdeq::params::kNumBands; ++b)
    {
        const auto& band = engine_.band (b);
        auto& peak = peaks[static_cast<std::size_t> (b)];
        // An idle band's detector is stopped and keeps its last level, so it is not read.
        if (band.active() || b == engine_.tapBand())
            peak.keyLevelDb = std::max (peak.keyLevelDb, static_cast<float> (band.levelDb()));
        if (band.active())
            peak.reductionDb = std::max (peak.reductionDb, static_cast<float> (band.reductionDb()));
    }
}

void SidechainEQAudioProcessor::captureDelta (const float* const* processed, int numMain, int numSamples) noexcept
{
    // A mono track fills both sides, as a mono key does, so tapSample's average is exact.
    for (std::size_t c = 0; c < tap_.size(); ++c)
    {
        const auto source = numMain == 1 ? std::size_t { 0 } : c;
        for (std::size_t i = 0; i < static_cast<std::size_t> (numSamples); ++i)
            tap_[c][i] = static_cast<float> (static_cast<double> (dry_[source][i]) - static_cast<double> (processed[source][i]));
    }
}

double SidechainEQAudioProcessor::tapSample (int channel, int numMain, int index) const noexcept
{
    const auto at = [&] (std::size_t c)
    { return static_cast<double> (sdeq::detail::finiteOrZero (tap_[c][static_cast<std::size_t> (index)])); };
    return numMain == 1 ? 0.5 * (at (0) + at (1)) : at (static_cast<std::size_t> (channel));
}

bool SidechainEQAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const int sc = layouts.inputBuses.size() > 1 ? layouts.inputBuses.getReference (1).size() : 0;
    return sdeq::isSupportedLayout (layouts.getMainInputChannelSet().size(),
                                    layouts.getMainOutputChannelSet().size(), sc);
}

void SidechainEQAudioProcessor::updateBandTargets (bool snap) noexcept
{
    for (int band = 0; band < sdeq::params::kNumBands; ++band)
    {
        const auto& a = bandAtomics_[static_cast<std::size_t> (band)];

        sdeq::BandParamValues v;
        v.on = a.on->load (std::memory_order_relaxed);
        v.type = a.type->load (std::memory_order_relaxed);
        v.freqHz = a.freq->load (std::memory_order_relaxed);
        v.q = a.q->load (std::memory_order_relaxed);
        v.gainDb = a.gain->load (std::memory_order_relaxed);
        v.thresholdDb = a.thresh->load (std::memory_order_relaxed);
        v.ratio = a.ratio->load (std::memory_order_relaxed);
        v.maxCutDb = a.maxCut->load (std::memory_order_relaxed);
        v.attackMs = a.attack->load (std::memory_order_relaxed);
        v.releaseMs = a.release->load (std::memory_order_relaxed);
        v.key = a.key->load (std::memory_order_relaxed);
        v.detFollow = a.detFollow->load (std::memory_order_relaxed);
        v.detFreqHz = a.detFreq->load (std::memory_order_relaxed);

        auto& sm = bandSmoothers_[static_cast<std::size_t> (band)];
        auto p = sdeq::toBandParams (v);

        const auto advance = [snap] (sdeq::ControlSmoother& smoother, double target)
        {
            if (snap)
                smoother.reset (target);
            else
            {
                smoother.setTarget (target);
                smoother.step();
            }
            return smoother.value();
        };
        p.freqHz = advance (sm.freq, p.freqHz);
        p.q = advance (sm.q, p.q);
        p.gainDb = advance (sm.gain, p.gainDb);
        p.thresholdDb = advance (sm.thresh, p.thresholdDb);
        p.ratio = advance (sm.ratio, p.ratio);
        p.maxCutDb = advance (sm.maxCut, p.maxCutDb);

        // An unchanged value makes Band::setParams a no-op, so calling this every tick is cheap.
        engine_.setBandParams (band, p);
    }
    if (snap)
        engine_.snapEnableFades(); // A band that is on at load starts fully on
}

void SidechainEQAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    constexpr int kMaxCh = sdeq::dsp::DynamicEqEngine::kMaxChannels;

    auto main = getBusBuffer (buffer, true, 0);
    auto sidechain = getBusBuffer (buffer, true, 1);
    const auto* scBus = getBus (true, 1);

    const int numSamples = buffer.getNumSamples();
    const int numMain = std::min (main.getNumChannels(), kMaxCh);
    // A key is present exactly when the sidechain bus is enabled and has channels. A silent
    // key is still a key (no reduction); it never switches the band to the main signal.
    const int numKey = (scBus != nullptr && scBus->isEnabled()) ? std::min (sidechain.getNumChannels(), kMaxCh) : 0;

    float* const* mainBase = main.getArrayOfWritePointers();
    const float* const* keyBase = sidechain.getArrayOfReadPointers();

    // Diagnostics: a pause between calls longer than 4 blocks (at least 50 ms) is a render gap.
    {
        const double sr = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
        const auto threshold = std::max<std::int64_t> (50'000'000, static_cast<std::int64_t> (4.0e9 * numSamples / sr));
        const auto now = std::chrono::duration_cast<std::chrono::nanoseconds> (
                             std::chrono::steady_clock::now().time_since_epoch()).count();
        keyProbe_->noteBlockTime (static_cast<std::int64_t> (now), threshold);
    }

    // This and the feeds below come before anything overwrites main.
    const auto keyState = sdeq::classifyKey (numKey > 0 ? keyBase : nullptr, numKey, mainBase, numMain, numSamples);
    keyProbe_->publish (keyState, scBus != nullptr && scBus->isEnabled(), numKey, numMain,
                        bypassParam_->load (std::memory_order_relaxed) >= 0.5f,
                        keyState == sdeq::KeyState::Silent && sdeq::isSilent (mainBase, numMain, numSamples));

    const bool feedReader = uiBus_.readerActive();
    if (feedReader)
    {
        uiBus_.input.push (mainBase, numMain, numSamples);
        uiBus_.sidechain.push (keyBase, numKey, numSamples);
    }

    const float monitor = monitorParam_->load (std::memory_order_relaxed);
    const auto monitorMode = monitor >= 1.5f   ? sdeq::MonitorMode::MainPlusSidechain
                             : monitor >= 0.5f ? sdeq::MonitorMode::Sidechain
                                               : sdeq::MonitorMode::Main;

    std::array<float*, kMaxCh> mainPtrs {};
    std::array<const float*, kMaxCh> keyPtrs {};

    // Chunks end on the 16-sample control grid, which is anchored to a counter carried across
    // blocks: the same samples see the same parameters whatever the host's block boundaries are.
    sdeq::MeterValues meters;
    int done = 0;
    while (done < numSamples)
    {
        const int len = std::min (numSamples - done, kControlInterval - tickPhase_);

        if (tickPhase_ == 0)
        {
            updateBandTargets (snapOnNextTick_);
            updateGlobalTargets (snapOnNextTick_);
            updateListen (snapOnNextTick_);
            snapOnNextTick_ = false;
        }
        tickPhase_ = (tickPhase_ + len) % kControlInterval;

        for (int c = 0; c < numMain; ++c)
            mainPtrs[static_cast<std::size_t> (c)] = mainBase[c] + done;
        for (int c = 0; c < numKey; ++c)
            keyPtrs[static_cast<std::size_t> (c)] = keyBase[c] + done;

        for (int c = 0; c < numMain; ++c)
            std::copy (mainPtrs[static_cast<std::size_t> (c)], mainPtrs[static_cast<std::size_t> (c)] + len,
                       dry_[static_cast<std::size_t> (c)].begin());

        const float* const* key = numKey > 0 ? keyPtrs.data() : nullptr;
        const std::array<float*, kMaxCh> tapPtrs { tap_[0].data(), tap_[1].data() };
        engine_.process (mainPtrs.data(), numMain, key, numKey, len, nullptr, tapPtrs.data());
        collectMeters (meters);
        if (listen_.source() == sdeq::ListenTarget::Delta)
            captureDelta (mainPtrs.data(), numMain, len);
        sdeq::applyMonitor (monitorMode, mainPtrs.data(), numMain, key, numKey, len);

        // Per sample: output gain (or the listened-to signal, which it does not touch), then the
        // listen fade, then the bypass crossfade against the untouched dry input.
        const bool listening = listen_.source() != sdeq::ListenTarget::Off;
        for (int i = 0; i < len; ++i)
        {
            const double gain = outputGainSmoother_.step();
            const double listenGain = listen_.step();
            if (bypassMix_ < bypassTarget_)
                bypassMix_ = std::min (bypassTarget_, bypassMix_ + bypassRamp_);
            else if (bypassMix_ > bypassTarget_)
                bypassMix_ = std::max (bypassTarget_, bypassMix_ - bypassRamp_);

            for (int c = 0; c < numMain; ++c)
            {
                float& s = mainPtrs[static_cast<std::size_t> (c)][i];
                const float dry = dry_[static_cast<std::size_t> (c)][static_cast<std::size_t> (i)];
                if (bypassMix_ >= 1.0)
                    s = dry;  // exact copy, so a non-finite wet value cannot leak through 0 * x
                else
                {
                    const double wet = (listening ? tapSample (c, numMain, i) : static_cast<double> (s) * gain) * listenGain;
                    s = bypassMix_ <= 0.0 ? static_cast<float> (wet)
                                          : static_cast<float> (wet * (1.0 - bypassMix_) + static_cast<double> (dry) * bypassMix_);
                }
            }
        }

        done += len;
    }
    uiBus_.publishMeters (meters);
    if (feedReader)
        uiBus_.output.push (mainBase, numMain, numSamples);
}

// Message thread only (hosts call these there); logging here is safe, unlike in processBlock.
void SidechainEQAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    sdeq::state::writeState (apvts_, dest);
    os_log (OS_LOG_DEFAULT, "SDEQ state-save fp=%08x n=%d",
            static_cast<unsigned> (sdeq::state::stateFingerprint (apvts_)), getParameters().size());
}

void SidechainEQAudioProcessor::setStateInformation (const void* data, int size)
{
    setListenTarget (sdeq::ListenTarget::Off);  // a loaded project always plays the full track
    const bool ok = sdeq::state::readState (apvts_, data, size);
    os_log (OS_LOG_DEFAULT, "SDEQ state-load fp=%08x n=%d ok=%d",
            static_cast<unsigned> (sdeq::state::stateFingerprint (apvts_)), getParameters().size(), ok ? 1 : 0);
}

void SidechainEQAudioProcessor::setListenTarget (sdeq::ListenTarget target) noexcept
{
    const bool known = target >= sdeq::ListenTarget::Off && target <= sdeq::ListenTarget::Delta;
    const auto next = known ? target : sdeq::ListenTarget::Off;
    if (listenRequest_.exchange (next, std::memory_order_relaxed) != next)
        os_log (OS_LOG_DEFAULT, "SDEQ listen target=%d", static_cast<int> (next));
}

juce::AudioProcessorEditor* SidechainEQAudioProcessor::createEditor()
{
    return new SidechainEQEditor (*this);
}

SidechainEQAudioProcessor::~SidechainEQAudioProcessor()
{
    // The logger is a message-thread Timer. If the host destroys us elsewhere, hand it to the
    // message thread so its timerCallback cannot race its own destruction.
    if (probeLogger_ != nullptr && ! juce::MessageManager::existsAndIsCurrentThread())
    {
        std::shared_ptr<sdeq::KeyProbeLogger> shared (std::move (probeLogger_));
        juce::MessageManager::callAsync ([l = std::move (shared)] {});
    }
}

void SidechainEQAudioProcessor::startDiagnostics()
{
    probeLogger_ = std::make_unique<sdeq::KeyProbeLogger> (keyProbe_);
}

const juce::String SidechainEQAudioProcessor::getProgramName (int index)
{
    return index == 0 ? "Build " + juce::String (JucePlugin_VersionString) : juce::String();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    auto processor = std::make_unique<SidechainEQAudioProcessor>();
    processor->startDiagnostics();
    return processor.release();
}
