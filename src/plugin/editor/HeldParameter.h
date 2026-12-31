#pragma once

#include <utility>

#include <juce_audio_processors/juce_audio_processors.h>

// A parameter moved by dragging or scrolling. Everything between hold() and release() is one gesture,
// which the host records as one automation move. Going out of scope releases too, so closing the
// window in the middle of a drag cannot leave a gesture open.
class HeldParameter
{
public:
    explicit HeldParameter (juce::RangedAudioParameter& parameter) : parameter_ (parameter) {}
    ~HeldParameter() { release(); }

    bool isHeld() const noexcept { return held_; }

    void hold()
    {
        if (! std::exchange (held_, true))
            parameter_.beginChangeGesture();
    }

    // Plain value, limited to the parameter's range and steps. Call it while held.
    void set (double value)
    {
        jassert (held_);
        const float normalised = parameter_.convertTo0to1 (static_cast<float> (value));
        if (! juce::approximatelyEqual (normalised, parameter_.getValue()))
            parameter_.setValueNotifyingHost (normalised);
    }

    void release()
    {
        if (std::exchange (held_, false))
            parameter_.endChangeGesture();
    }

private:
    juce::RangedAudioParameter& parameter_;
    bool held_ { false };

    JUCE_DECLARE_NON_COPYABLE (HeldParameter)
};
