#include "plugin/editor/BandMeter.h"

#include <algorithm>
#include <cstdlib>

#include "plugin/editor/BandColours.h"
#include "plugin/editor/DragStart.h"

namespace {
constexpr float kKeyFallDbPerSecond = 20.0f;
constexpr double kStoppedAfterSeconds = 0.3;  // longer than any host's block
constexpr float kKeyRangeDb = 80.0f;          // -80..0 dB, the Threshold knob's range
constexpr float kCutRangeDb = 24.0f;          // the Max Cut knob's range
constexpr int kNameWidth = 26;
constexpr int kValueWidth = 50;
constexpr int kMarkGrabWidth = 8;  // pixels either side
} // namespace

BandMeter::BandMeter (juce::Colour keyColour) : keyColour_ (keyColour)
{
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);  // hitTest leaves only the mark
}

void BandMeter::setThresholdDb (float thresholdDb)
{
    thresholdDb_ = thresholdDb;
    refresh();
}

void BandMeter::update (const sdeq::BandMeterValues& values, bool hasNewData, double seconds)
{
    secondsWithoutData_ = hasNewData ? 0.0 : secondsWithoutData_ + seconds;
    if (secondsWithoutData_ >= kStoppedAfterSeconds)
        shown_ = {};
    else if (hasNewData)
    {
        // Cut is shown as it is: it already moves with the band's own attack and release.
        shown_.keyLevelDb = std::max (values.keyLevelDb, shown_.keyLevelDb - kKeyFallDbPerSecond * static_cast<float> (seconds));
        shown_.reductionDb = values.reductionDb;
    }
    else
    {
        // The bars hold: a large host block can last longer than a screen frame.
        shown_.keyLevelDb = std::max (values.keyLevelDb, shown_.keyLevelDb);
        shown_.reductionDb = std::max (values.reductionDb, shown_.reductionDb);
    }
    refresh();
}

int BandMeter::barLength() const noexcept
{
    return std::max (0, getWidth() - kNameWidth - kValueWidth);
}

BandMeter::Drawing BandMeter::layout() const
{
    const auto pixels = [this] (float fraction)
    { return juce::roundToInt (std::clamp (fraction, 0.0f, 1.0f) * static_cast<float> (barLength())); };
    return { pixels (1.0f + shown_.keyLevelDb / kKeyRangeDb), pixels (1.0f + thresholdDb_ / kKeyRangeDb),
             pixels (shown_.reductionDb / kCutRangeDb), juce::roundToInt (shown_.reductionDb * 10.0f) };
}

void BandMeter::refresh()
{
    const auto next = layout();
    if (next == drawn_)
        return;
    drawn_ = next;
    repaint();
}

bool BandMeter::hitTest (int x, int y)
{
    return y < getHeight() / 2 && std::abs (x - kNameWidth - drawn_.thresholdX) <= kMarkGrabWidth;
}

void BandMeter::mouseDown (const juce::MouseEvent& e)
{
    drag_.reset();
    if (e.mods.isLeftButtonDown())
        drag_ = Drag { thresholdDb_ };
    if (onMarkPressed)
        onMarkPressed();
}

void BandMeter::mouseDrag (const juce::MouseEvent& e)
{
    if (! drag_ || barLength() == 0 || (! drag_->moving && ! sdeq::ui::isDrag (e)))
        return;
    drag_->moving = true;
    const float movedDb = (e.position.x - e.mouseDownPosition.x) * kKeyRangeDb / static_cast<float> (barLength());
    if (onMarkDragged)
        onMarkDragged (std::clamp (drag_->fromDb + movedDb, -kKeyRangeDb, 0.0f));
}

void BandMeter::mouseUp (const juce::MouseEvent&)
{
    if (onMarkReleased)
        onMarkReleased();
}

void BandMeter::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    auto keyRow = area.removeFromTop (getHeight() / 2);
    auto cutRow = area;
    const auto drawRow = [&g, this] (juce::Rectangle<int> row, const char* name, int width, juce::Colour colour)
    {
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.drawText (name, row.removeFromLeft (kNameWidth), juce::Justification::centredLeft, false);
        const auto track = row.removeFromLeft (barLength()).reduced (0, 3);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRect (track);
        g.setColour (colour);
        g.fillRect (track.withWidth (width));
        return track;
    };

    g.setFont (juce::FontOptions (11.0f));
    const auto keyTrack = drawRow (keyRow, "Key", drawn_.keyWidth, keyColour_);
    g.setColour (juce::Colours::white);
    g.fillRect (keyTrack.getX() + std::clamp (drawn_.thresholdX - 1, 0, std::max (0, keyTrack.getWidth() - 2)),
                keyRow.getY() + 1, 2, keyRow.getHeight() - 2);

    drawRow (cutRow, "Cut", drawn_.cutWidth, sdeq::ui::curveColour());
    g.setColour (juce::Colours::white.withAlpha (0.8f));
    g.drawText (juce::String (-drawn_.cutTenths / 10.0, 1) + " dB", cutRow.removeFromRight (kValueWidth),
                juce::Justification::centredRight, false);
}
