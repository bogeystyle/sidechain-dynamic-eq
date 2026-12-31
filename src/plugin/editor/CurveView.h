#pragma once

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/CurveGeometry.h"
#include "plugin/CurveModel.h"
#include "plugin/editor/HeldParameter.h"

// The combined EQ curve. The solid line is what the audio gets right now, ducking included. While a
// band cuts, a dashed line shows the setting it returns to. Reads raw parameter values on the message
// thread and repaints only when one of them, or a cut, visibly changed.
//
// Each band's numbered point is also a control: drag it for frequency and gain, scroll on it for Q,
// double-click it for on/off. A click alone writes nothing.
class CurveView : public juce::Component, private juce::Timer
{
public:
    CurveView (juce::AudioProcessorValueTreeState& apvts, std::function<double()> sampleRate);
    ~CurveView() override;

    // The same numbers paint() draws: the settings alone, and with the current cuts.
    double responseDbAt (double freqHz) const;
    double liveResponseDbAt (double freqHz) const;

    // How many dB each band is cutting right now.
    void setReductions (const std::array<double, 4>& cutsDb);
    void setSelectedBand (int band0to3);
    std::function<void (int band0to3)> onBandSelected;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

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
    void showChanges();
    sdeq::CurveGeometry geometry() const noexcept;
    std::optional<int> pointAt (juce::Point<float>) const;
    void select (int band0to3);
    void endDrag();
    void endScroll();
    double sampleRate() const { return sampleRate_ ? sampleRate_() : 0.0; }
    void showReadout();

    std::array<BandRaw, 4> raw_ {};
    std::array<float, 21> last_ {};
    std::function<double()> sampleRate_;
    std::array<double, 4> cutsDb_ {};
    int selected_ { 0 };
    juce::Label readout_;

    // The dashed setting line. It holds still while the live line moves, so it is kept between frames.
    struct SettingLine
    {
        std::array<float, 21> madeFrom {};
        float width { 0.0f };
        std::vector<sdeq::CurvePoint> points;  // from right to left
        juce::Path dashes;
    };
    SettingLine setting_;

    struct Controls
    {
        HeldParameter on, freq, q, gain;
    };
    std::array<std::unique_ptr<Controls>, 4> controls_;
    struct Drag
    {
        int band;
        juce::Point<float> toCentre;  // from the pointer to the point's centre
        double freqHz;                // at the press
        bool moving { false };
    };
    std::optional<Drag> drag_;
    double lastScrollMs_ { 0.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CurveView)
};
