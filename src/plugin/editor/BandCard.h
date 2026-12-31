#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <utility>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/editor/BandMeter.h"
#include "plugin/editor/HeldParameter.h"

// One band at a glance: on/off, filter type, Listen, live meter and what it listens to. Always
// visible; a click anywhere on it, its buttons included, selects the band.
class BandCard : public juce::Component
{
public:
    BandCard (juce::AudioProcessorValueTreeState& apvts, int bandIndex0to3);
    ~BandCard() override;

    juce::StringArray attachedParameterIds() const { return onButton_.getComponentID(); }

    std::function<void()> onSelected;
    void setSelected (bool selected);
    bool isSelected() const noexcept { return selected_; }

    // The Listen button is not a parameter: the owner decides what a click does and lights it.
    std::function<void()> onListenClicked;
    void setListening (bool listening);

    // Shows one meter reading and the band's current threshold, type and key source.
    void update (const sdeq::BandMeterValues& values, bool hasNewData, double seconds, bool sidechainMissing);

    float cutDb() const noexcept { return meter_.cutDb(); }  // as shown

    // On, set to the sidechain, but there is none to hear.
    bool needsSidechain() const noexcept { return needsSidechain_; }

    void mouseDown (const juce::MouseEvent&) override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void select();
    void showParameters (bool sidechainMissing);

    juce::Colour colour_;
    bool selected_ { false }, needsSidechain_ { false };
    const std::atomic<float>& on_;
    const std::atomic<float>& threshold_;
    const std::atomic<float>& key_;
    const juce::AudioParameterChoice* type_;
    juce::ToggleButton onButton_;
    juce::Label typeLabel_, sourceLabel_;
    juce::TextButton listenButton_ { "Listen" };
    BandMeter meter_;
    HeldParameter heldThreshold_;  // while its mark is dragged
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAttachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BandCard)
};
