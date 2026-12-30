#pragma once

#include <array>
#include <atomic>
#include <functional>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/CurveModel.h"

// Static combined EQ curve (ducking is not shown). Reads raw parameter values on the message
// thread; a 30 Hz timer repaints only when one of the 20 curve-relevant values changed.
class CurveView : public juce::Component, private juce::Timer
{
public:
    CurveView (juce::AudioProcessorValueTreeState& apvts, std::function<double()> sampleRate);
    ~CurveView() override;

    // The same numbers paint() draws.
    double responseDbAt (double freqHz) const;

    double liveResponseDbAt (double freqHz) const { return responseDbAt (freqHz); }
    void setReductions (const std::array<double, 4>&) {}
    void setSelectedBand (int) {}

    void paint (juce::Graphics&) override;

private:
    struct BandRaw
    {
        std::atomic<float>* on = nullptr;
        std::atomic<float>* type = nullptr;
        std::atomic<float>* freq = nullptr;
        std::atomic<float>* q = nullptr;
        std::atomic<float>* gain = nullptr;
    };

    std::array<float, 21> snapshot() const noexcept;
    std::array<sdeq::CurveBand, 4> currentBands() const noexcept;
    void timerCallback() override;

    std::array<BandRaw, 4> raw_ {};
    std::array<float, 21> last_ {};
    std::function<double()> sampleRate_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CurveView)
};
