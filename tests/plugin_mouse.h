#pragma once

// Mouse input and host-side recording for the editor tests.

#include <catch2/catch_test_macros.hpp>

#include <map>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace sdeq::test {

// A mouse over one window. A press goes to whatever really lies under the pointer, and that component
// then gets the drag and the release, as on screen. Positions are in the window's coordinates.
class TestMouse
{
public:
    explicit TestMouse (juce::Component& window) : window_ (window)
    {
        window.setVisible (true);  // hit testing skips hidden components
    }

    void press (juce::Point<float> at, int clicks = 1)
    {
        down_ = at;
        target_ = under (at);
        target_->mouseDown (event (*target_, at, clicks, false));
    }
    void dragTo (juce::Point<float> at)
    {
        at_ = at;
        target_->mouseDrag (event (*target_, at, 1, true));
    }
    void release()
    {
        target_->mouseUp (event (*target_, at_, 1, at_ != down_));
    }
    void click (juce::Point<float> at)
    {
        press (at);
        at_ = at;
        release();
    }
    void doubleClick (juce::Point<float> at, juce::Point<float> secondPressMoves = {})
    {
        click (at);
        press (at, 2);
        dragTo (at + secondPressMoves);
        release();
        target_->mouseDoubleClick (event (*target_, at, 2, false));
    }
    void scroll (juce::Point<float> at, float deltaY, bool reversed = false, bool inertial = false)
    {
        auto* c = under (at);
        down_ = at;
        c->mouseWheelMove (event (*c, at, 0, false), { 0.0f, deltaY, reversed, true, inertial });
    }

private:
    juce::Component* under (juce::Point<float> at)
    {
        auto* c = window_.getComponentAt (at);
        REQUIRE (c != nullptr);
        return c;
    }
    juce::MouseEvent event (juce::Component& c, juce::Point<float> at, int clicks, bool dragged) const
    {
        using Source = juce::MouseInputSource;
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), c.getLocalPoint (&window_, at),
                 juce::ModifierKeys::leftButtonModifier, Source::defaultPressure, Source::defaultOrientation,
                 Source::defaultRotation, Source::defaultTiltX, Source::defaultTiltY, &c, &c, now,
                 c.getLocalPoint (&window_, down_), now, clicks, dragged };
    }

    juce::Component& window_;
    juce::Component* target_ = nullptr;
    juce::Point<float> down_, at_;
};

// What a host records: which parameters changed, and the gestures around the changes.
class HostRecorder : private juce::AudioProcessorListener
{
public:
    explicit HostRecorder (juce::AudioProcessor& p) : processor_ (p) { p.addListener (this); }
    ~HostRecorder() override { processor_.removeListener (this); }

    struct Lane
    {
        int begins { 0 }, ends { 0 }, changes { 0 }, changesOutside { 0 };
        bool operator== (const Lane&) const = default;
    };
    Lane lane (const juce::String& id) const
    {
        const auto found = lanes_.find (id);
        return found == lanes_.end() ? Lane {} : found->second;
    }
    // The parameters touched in any way, in id order, e.g. "b1_freq b1_gain".
    juce::String touched() const
    {
        juce::StringArray ids;
        for (const auto& [id, lane] : lanes_)
            ids.add (id);
        return ids.joinIntoString (" ");
    }
    void clear() { lanes_.clear(); }

private:
    Lane& at (int index)
    {
        return lanes_[dynamic_cast<juce::AudioProcessorParameterWithID&> (*processor_.getParameters()[index]).paramID];
    }
    void audioProcessorParameterChanged (juce::AudioProcessor*, int index, float) override
    {
        auto& lane = at (index);
        ++lane.changes;
        lane.changesOutside += lane.begins == lane.ends;
    }
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int index) override { ++at (index).begins; }
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int index) override { ++at (index).ends; }
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}

    juce::AudioProcessor& processor_;
    std::map<juce::String, Lane> lanes_;
};

} // namespace sdeq::test
