#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

class BandCard : public juce::Component
{
public:
    BandCard (juce::AudioProcessorValueTreeState&, int) {}
    juce::StringArray attachedParameterIds() const { return {}; }
    bool isSelected() const noexcept { return false; }
};
