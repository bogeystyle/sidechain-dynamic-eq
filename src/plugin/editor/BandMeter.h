#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/UiBus.h"

// One band's live meter: "Key" (what the detector hears, with a mark at Threshold) above "Cut".
// Bars jump up at once and fall steadily.
class BandMeter : public juce::Component
{
public:
    explicit BandMeter (juce::Colour keyColour) : keyColour_ (keyColour) {}

    void setThresholdDb (float) {}
    // hasNewData = the audio thread published since the last call. seconds = time since then.
    void update (const sdeq::BandMeterValues&, bool /*hasNewData*/, double /*seconds*/) {}

    float keyLevelDb() const noexcept { return shown_.keyLevelDb; }
    float cutDb() const noexcept { return shown_.reductionDb; }

    void paint (juce::Graphics&) override {}

private:
    juce::Colour keyColour_;
    sdeq::BandMeterValues shown_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BandMeter)
};
