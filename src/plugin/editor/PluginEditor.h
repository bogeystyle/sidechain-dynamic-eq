#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/PluginProcessor.h"
#include "plugin/SidechainStatus.h"
#include "plugin/editor/BandCard.h"
#include "plugin/editor/BandPanel.h"
#include "plugin/editor/CurveView.h"

// The editor: top row, curve, four band cards and the selected band's controls. Parameters are
// bound through attachments only; nothing here touches the audio thread. Listen and Delta last
// only as long as the window: destroying the editor turns them off.
class SidechainEQEditor : public juce::AudioProcessorEditor,
                          private juce::Timer
{
public:
    explicit SidechainEQEditor (SidechainEQAudioProcessor&);
    ~SidechainEQEditor() override;

    // Every parameter id with a control attached (55, each once).
    juce::StringArray attachedParameterIds() const;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    // The processor owns the listen target and can drop it by itself (a loaded project), so the
    // buttons follow it.
    void timerCallback() override;
    void toggleTarget (sdeq::ListenTarget target);
    void showListenTarget();
    void selectBand (int band0to3);
    void showMeters();
    void showSidechainStatus();

    SidechainEQAudioProcessor& processor_;
    std::uint64_t meteredBlocks_ { 0 }, probedBlocks_ { 0 };
    sdeq::SidechainStatus sidechainStatus_;
    double lastMeterMs_ { 0.0 };
    juce::LookAndFeel_V4 lookAndFeel_ { juce::LookAndFeel_V4::getDarkColourScheme() };
    juce::ToggleButton bypassButton_;
    juce::Label outputGainLabel_;
    juce::Slider outputGainSlider_;
    juce::Label monitorLabel_;
    juce::ComboBox monitorCombo_;
    juce::TextButton deltaButton_ { "Delta" };
    juce::Label sidechainLabel_;
    CurveView curve_;
    std::array<std::unique_ptr<BandCard>, 4> cards_;
    std::array<std::unique_ptr<BandPanel>, 4> panels_;  // all bound; one is visible
    // Declared last so the attachments go before the controls they bind.
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outputGainAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> monitorAttachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SidechainEQEditor)
};
