#pragma once

#include <array>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/PluginProcessor.h"
#include "plugin/editor/BandStrip.h"
#include "plugin/editor/CurveView.h"

// Stopgap editor (before Phase 6): top row, static curve, four band strips. Parameters are
// bound through attachments only; nothing here touches the audio thread.
class SidechainEQEditor : public juce::AudioProcessorEditor
{
public:
    explicit SidechainEQEditor (SidechainEQAudioProcessor&);
    ~SidechainEQEditor() override;

    // Every parameter id with a control attached (55, each once).
    juce::StringArray attachedParameterIds() const;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::LookAndFeel_V4 lookAndFeel_ { juce::LookAndFeel_V4::getDarkColourScheme() };
    juce::ToggleButton bypassButton_;
    juce::Label outputGainLabel_;
    juce::Slider outputGainSlider_;
    juce::Label monitorLabel_;
    juce::ComboBox monitorCombo_;
    CurveView curve_;
    std::array<std::unique_ptr<BandStrip>, 4> strips_;
    // Declared last so the attachments go before the controls they bind.
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outputGainAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> monitorAttachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SidechainEQEditor)
};
