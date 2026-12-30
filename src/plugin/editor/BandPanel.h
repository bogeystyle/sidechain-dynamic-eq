#pragma once

#include <array>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

// The selected band's controls in one row: everything but on/off, which its card has. Bound to
// the APVTS through attachments only.
class BandPanel : public juce::Component
{
public:
    BandPanel (juce::AudioProcessorValueTreeState& apvts, int bandIndex0to3);
    ~BandPanel() override;

    const juce::StringArray& attachedParameterIds() const noexcept { return attachedIds_; }
    bool isDetectorFreqEnabled() const noexcept { return knobs_[kDetFreqKnob].slider.isEnabled(); }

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
    juce::ToggleButton detFollowButton_;
    juce::ComboBox typeCombo_, keyCombo_;
    std::array<Knob, kNumKnobs> knobs_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> detFollowAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> typeAttachment_, keyAttachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BandPanel)
};
