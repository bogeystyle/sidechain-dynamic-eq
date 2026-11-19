#include "plugin/PluginProcessor.h"

#include "plugin/LayoutRules.h"
#include "plugin/MonitorMix.h"

#include <os/log.h>

SidechainEQAudioProcessor::SidechainEQAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(),
                                      SDEQ_SIDECHAIN_DEFAULT_ON != 0))
{
    addParameter (monitor = new juce::AudioParameterChoice (
                      { "monitor", 1 }, "Monitor",
                      juce::StringArray { "Main", "Sidechain", "Main + Sidechain" }, 0));
}

void SidechainEQAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto* scBus = getBus (true, 1);
    const int sc = (scBus != nullptr && scBus->isEnabled()) ? scBus->getNumberOfChannels() : 0;
    os_log (OS_LOG_DEFAULT, "SDEQ sr=%.0f block=%d mainIn=%d mainOut=%d sc=%d",
            sampleRate, samplesPerBlock, getTotalNumInputChannels() - sc,
            getTotalNumOutputChannels(), sc);
}

bool SidechainEQAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const int sc = layouts.inputBuses.size() > 1 ? layouts.inputBuses.getReference (1).size() : 0;
    return sdeq::isSupportedLayout (layouts.getMainInputChannelSet().size(),
                                    layouts.getMainOutputChannelSet().size(), sc);
}

void SidechainEQAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    auto main = getBusBuffer (buffer, true, 0);
    auto sidechain = getBusBuffer (buffer, true, 1);
    const auto* scBus = getBus (true, 1);
    const int numSidechain = (scBus != nullptr && scBus->isEnabled()) ? sidechain.getNumChannels() : 0;

    sdeq::applyMonitor (static_cast<sdeq::MonitorMode> (monitor->getIndex()),
                        main.getArrayOfWritePointers(), main.getNumChannels(),
                        sidechain.getArrayOfReadPointers(), numSidechain,
                        buffer.getNumSamples());
}

juce::AudioProcessorEditor* SidechainEQAudioProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor (*this);
}

const juce::String SidechainEQAudioProcessor::getProgramName (int index)
{
    return index == 0 ? "Build " + juce::String (JucePlugin_VersionString) : juce::String();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SidechainEQAudioProcessor();
}
