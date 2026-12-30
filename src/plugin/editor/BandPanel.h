#pragma once

#include <array>
#include <functional>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/editor/BandMeter.h"

// One band's 13 controls, bound to the APVTS through attachments only. Reusable by the
// interactive editor.
class BandPanel : public juce::Component
{
public:
    BandPanel (juce::AudioProcessorValueTreeState& apvts, int bandIndex0to3);
    ~BandPanel() override;

    const juce::StringArray& attachedParameterIds() const noexcept { return attachedIds_; }
    bool isDetectorFreqEnabled() const noexcept { return knobs_[kDetFreqKnob].slider.isEnabled(); }

    // The Listen button is not a parameter: the owner decides what a click does and lights it.
    std::function<void()> onListenClicked;
    void setListening (bool listening);

    // Passes one meter reading on, with the band's current threshold.
    void updateMeter (const sdeq::BandMeterValues& values, bool hasNewData, double seconds);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    static constexpr int kNumKnobs = 9;
    static constexpr int kThresholdKnob = 3;
    static constexpr int kDetFreqKnob = 8;

    void addKnob (Knob& knob, const juce::String& paramId, const juce::String& text);
    void addToggle (juce::ToggleButton& button, std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>& attachment,
                    const juce::String& paramId, const juce::String& text);
    void addCombo (juce::ComboBox& combo, std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& attachment,
                   const juce::String& paramId);
    void updateDetectorFreqEnabled();

    juce::AudioProcessorValueTreeState& apvts_;
    juce::StringArray attachedIds_;
    juce::Label title_;
    juce::TextButton listenButton_ { "Listen" };
    BandMeter meter_;
    juce::ToggleButton onButton_, detFollowButton_;
    juce::ComboBox typeCombo_, keyCombo_;
    std::array<Knob, kNumKnobs> knobs_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAttachment_, detFollowAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> typeAttachment_, keyAttachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BandPanel)
};
