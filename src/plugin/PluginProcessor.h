#pragma once

#include <array>
#include <atomic>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>

#include "dsp/DynamicEqEngine.h"
#include "plugin/KeyProbe.h"
#include "plugin/ListenStage.h"
#include "plugin/ParameterLayout.h"
#include "plugin/Smoothing.h"
#include "plugin/UiBus.h"

class SidechainEQAudioProcessor : public juce::AudioProcessor
{
public:
    // Parameters are applied to the engine every kControlInterval samples, counted from
    // prepareToPlay and carried across blocks, so the output does not depend on the host's block size.
    static constexpr int kControlInterval = 16;

    SidechainEQAudioProcessor();
    ~SidechainEQAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    // Clears engine state only. Parameter values and smoother targets survive (auval's
    // parameter-retention check).
    void reset() override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParameter_; }
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts_; }

    // Plays what one band's detector hears, or only what the EQ changes (Delta), instead of the
    // normal output. Never a parameter and
    // never saved: a new processor and every loaded state start at Off, and offline renders ignore
    // it. Not for the audio thread, because a change is logged.
    void setListenTarget (sdeq::ListenTarget target) noexcept;
    sdeq::ListenTarget listenTarget() const noexcept { return listenRequest_.load (std::memory_order_relaxed); }

    // Meter data for the editor.
    sdeq::UiBus& uiBus() noexcept { return uiBus_; }

    // Starts logging what the host routes into the sidechain (message thread). Only the plugin
    // entry point calls it, so offline tests run without a logger.
    void startDiagnostics();
    const sdeq::KeyProbe& keyProbe() const noexcept { return *keyProbe_; }
    std::shared_ptr<const sdeq::KeyProbe> keyProbeHandle() const noexcept { return keyProbe_; }

private:
    // The 13 raw parameter values of one band, cached in the constructor. The audio thread
    // never looks parameters up by ID.
    struct BandAtomics
    {
        std::atomic<float>* on = nullptr;
        std::atomic<float>* type = nullptr;
        std::atomic<float>* freq = nullptr;
        std::atomic<float>* q = nullptr;
        std::atomic<float>* gain = nullptr;
        std::atomic<float>* thresh = nullptr;
        std::atomic<float>* ratio = nullptr;
        std::atomic<float>* maxCut = nullptr;
        std::atomic<float>* attack = nullptr;
        std::atomic<float>* release = nullptr;
        std::atomic<float>* key = nullptr;
        std::atomic<float>* detFollow = nullptr;
        std::atomic<float>* detFreq = nullptr;
    };

    // The six smoothed fields of one band (freq and Q in the log domain). Attack, release, type,
    // key, detector-follow and on/off are applied at the tick without smoothing.
    struct BandSmoothers
    {
        sdeq::ControlSmoother freq, q, gain, thresh, ratio, maxCut;
    };

    // Reads every band's atomics, smooths them and hands the engine its new targets (audio thread,
    // once per tick). snap = jump the smoothers to their targets (first tick after prepareToPlay).
    void updateBandTargets (bool snap) noexcept;
    // Output gain and bypass targets, read once per tick; snap = apply instantly (first tick).
    void updateGlobalTargets (bool snap) noexcept;

    juce::AudioProcessorValueTreeState apvts_;
    std::atomic<float>* monitorParam_ = nullptr;
    std::atomic<float>* outputGainParam_ = nullptr;
    std::atomic<float>* bypassParam_ = nullptr;
    std::array<BandAtomics, sdeq::params::kNumBands> bandAtomics_ {};

    sdeq::dsp::DynamicEqEngine engine_;
    int tickPhase_ = 0;  // samples since prepareToPlay, modulo kControlInterval
    std::array<BandSmoothers, sdeq::params::kNumBands> bandSmoothers_ {};
    // Set in prepareToPlay: the first control tick applies every value instantly (first-block
    // rule) instead of ramping from defaults.
    bool snapOnNextTick_ = true;

    juce::AudioParameterBool* bypassParameter_ = nullptr;
    sdeq::ControlSmoother outputGainSmoother_;  // linear gain, stepped per sample
    double bypassMix_ = 0.0;                    // 0 = wet, 1 = dry (exact copy)
    double bypassTarget_ = 0.0;
    double bypassRamp_ = 1.0;                   // per-sample change, 10 ms end to end
    // Untouched copy of the dry input for one chunk (chunks never exceed kControlInterval).
    std::array<std::array<float, kControlInterval>, sdeq::dsp::DynamicEqEngine::kMaxChannels> dry_ {};

    // Reads the listen request once per tick; snap = switch instantly (first tick).
    void updateListen (bool snap) noexcept;
    // Raises the block's meter values to the engine's current ones (once per chunk).
    void collectMeters (sdeq::MeterValues& peaks) const noexcept;
    // Fills the tap with dry input minus the engine's output, for Delta.
    void captureDelta (const float* const* processed, int numMain, int numSamples) noexcept;
    // The listened-to sample for a main channel, from the tap.
    double tapSample (int channel, int numMain, int index) const noexcept;

    sdeq::ListenStage listen_;
    std::array<std::array<float, kControlInterval>, sdeq::dsp::DynamicEqEngine::kMaxChannels> tap_ {};
    std::atomic<sdeq::ListenTarget> listenRequest_ { sdeq::ListenTarget::Off };
    static_assert (std::atomic<sdeq::ListenTarget>::is_always_lock_free);

    sdeq::UiBus uiBus_;

    std::shared_ptr<sdeq::KeyProbe> keyProbe_ { std::make_shared<sdeq::KeyProbe>() };  // allocated at construction, never on the audio thread
    std::unique_ptr<sdeq::KeyProbeLogger> probeLogger_;  // shares keyProbe_; may outlive the processor (see destructor)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SidechainEQAudioProcessor)
};
