#pragma once

// Helpers shared by the JUCE-facing processor tests (sdeq_plugin_tests; sdeq_tests stays
// JUCE-free). Every processor-vs-engine oracle in this phase gets its engine from
// makeOracleEngine() and nowhere else, so a change to the processor's engine setup is
// mirrored in this one place.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "dsp/DynamicEqEngine.h"
#include "plugin/ParamMap.h"
#include "plugin/ParameterLayout.h"
#include "plugin/PluginProcessor.h"

namespace sdeq::test {

// [channel][sample]. For processInBlocks the channel order is the host layout: main first,
// key channels after.
using Planar = std::vector<std::vector<float>>;

// APVTS starts a timer, so a MessageManager has to exist before a processor is built.
// Declare the fixture first in a test (or helper) so it is destroyed after the processor.
struct PluginFixture
{
    juce::ScopedJuceInitialiser_GUI juceInit;
};

// Sets a parameter by plain (un-normalised) value, as a host would.
inline void setParam (SidechainEQAudioProcessor& p, const juce::String& id, float plainValue)
{
    auto* param = p.getAPVTS().getParameter (id);
    REQUIRE (param != nullptr);
    param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
}

// The plain value the audio thread sees (the cached atomic behind getRawParameterValue).
inline float getParam (SidechainEQAudioProcessor& p, const juce::String& id)
{
    const auto* raw = p.getAPVTS().getRawParameterValue (id);
    REQUIRE (raw != nullptr);
    return raw->load();
}

// All 13 values of one band as the processor reads them (after the parameter's own
// snapping), so an oracle built from them sees exactly what the processor saw.
inline sdeq::BandParamValues readBandValues (SidechainEQAudioProcessor& p, int band0to3)
{
    namespace ids = sdeq::params;
    const auto get = [&] (std::string_view suffix) { return getParam (p, ids::bandParamId (band0to3, suffix)); };

    sdeq::BandParamValues v;
    v.on = get (ids::kOn);
    v.type = get (ids::kType);
    v.freqHz = get (ids::kFreq);
    v.q = get (ids::kQ);
    v.gainDb = get (ids::kGain);
    v.thresholdDb = get (ids::kThresh);
    v.ratio = get (ids::kRatio);
    v.maxCutDb = get (ids::kMaxCut);
    v.attackMs = get (ids::kAttack);
    v.releaseMs = get (ids::kRelease);
    v.key = get (ids::kKey);
    v.detFollow = get (ids::kDetFollow);
    v.detFreqHz = get (ids::kDetFreq);
    return v;
}

// Sets main in/out to mainSet and the sidechain input to keySet (juce::AudioChannelSet::disabled()
// turns the key bus off). Call before prepareProcessor.
inline void setLayout (SidechainEQAudioProcessor& p, const juce::AudioChannelSet& mainSet,
                       const juce::AudioChannelSet& keySet)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (mainSet);
    layout.inputBuses.add (keySet);
    layout.outputBuses.add (mainSet);
    REQUIRE (p.setBusesLayout (layout));
}

// What a host does before the first block.
inline void prepareProcessor (SidechainEQAudioProcessor& p, double sampleRate, int maxBlockSize)
{
    p.setRateAndBufferSizeDetails (sampleRate, maxBlockSize);
    p.prepareToPlay (sampleRate, maxBlockSize);
}

// Runs a planar buffer through p.processBlock in blocks of blockSize (the last block may be
// shorter) and returns the processed copy. The buffer has max(totalIn, totalOut) channels, main
// first and the key channels after. Call setLayout and prepareProcessor first.
inline Planar processInBlocks (SidechainEQAudioProcessor& p, Planar planar, int blockSize)
{
    REQUIRE (blockSize > 0);
    REQUIRE (! planar.empty());

    const int numChannels = static_cast<int> (planar.size());
    const int total = static_cast<int> (planar.front().size());
    std::vector<float*> ptrs (planar.size());
    juce::MidiBuffer midi;

    for (int start = 0; start < total; start += blockSize)
    {
        const int n = std::min (blockSize, total - start);
        for (std::size_t c = 0; c < planar.size(); ++c)
            ptrs[c] = planar[c].data() + start;

        juce::AudioBuffer<float> block (ptrs.data(), numChannels, n);
        p.processBlock (block, midi);
    }
    return planar;
}

// The engine a processor-vs-engine oracle compares against: configured exactly as
// SidechainEQAudioProcessor::prepareToPlay plus its first control tick configure engine_
// (prepare, NoKeyPolicy::UseInternal, then every band's params). When a later plan changes
// the processor's engine setup (plan 05 adds the enable fade), update this in the same commit.
inline sdeq::dsp::DynamicEqEngine makeOracleEngine (double sampleRate,
                                                    const std::array<sdeq::dsp::BandParams, 4>& bands)
{
    sdeq::dsp::DynamicEqEngine engine;
    engine.setEnableFadeMs (5.0);
    engine.prepare (sampleRate);
    engine.setNoKeyPolicy (sdeq::dsp::NoKeyPolicy::UseInternal);
    for (std::size_t b = 0; b < bands.size(); ++b)
        engine.setBandParams (static_cast<int> (b), bands[b]);
    engine.snapEnableFades();
    return engine;
}

} // namespace sdeq::test
