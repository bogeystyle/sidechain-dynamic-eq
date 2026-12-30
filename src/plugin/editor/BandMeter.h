#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/UiBus.h"

// One band's live meter: "Key" (what the detector hears, with a mark at Threshold) above "Cut".
// Key jumps up at once and falls steadily. Cut follows the band's real attack and release.
class BandMeter : public juce::Component
{
public:
    explicit BandMeter (juce::Colour keyColour);

    void setThresholdDb (float thresholdDb);
    // hasNewData = the audio thread published since the last call. seconds = time since then.
    void update (const sdeq::BandMeterValues& values, bool hasNewData, double seconds);

    float keyLevelDb() const noexcept { return shown_.keyLevelDb; }
    float cutDb() const noexcept { return shown_.reductionDb; }

    void paint (juce::Graphics&) override;
    void resized() override { drawn_ = layout(); }

private:
    // Everything paint() depends on, so a meter is redrawn only when a pixel would change.
    struct Drawing
    {
        int keyWidth { 0 }, thresholdX { 0 }, cutWidth { 0 }, cutTenths { 0 };
        bool operator== (const Drawing&) const = default;
    };
    Drawing layout() const;
    void refresh();
    int barLength() const noexcept;

    juce::Colour keyColour_;
    sdeq::BandMeterValues shown_;
    float thresholdDb_ { -30.0f };
    double secondsWithoutData_ { 0.0 };
    Drawing drawn_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BandMeter)
};
