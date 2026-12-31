#include "plugin/editor/CurveView.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "plugin/ParamMap.h"
#include "plugin/ParameterLayout.h"
#include "plugin/editor/BandColours.h"
#include "plugin/editor/DragStart.h"
#include "plugin/editor/KnobScale.h"
#include "plugin/editor/ValueFormat.h"

namespace ids = sdeq::params;
using sdeq::ui::kFrequencyScale;

namespace {
constexpr double kCutStepDb = 0.05;  // a third of a pixel
constexpr float kPointRadius = 7.5f;
constexpr float kSelectedPointRadius = 10.0f;
constexpr float kGrabRadius = 14.0f;
constexpr double kScrollEndsAfterMs = 300.0;
constexpr double kQDoublingsPerScroll = 5.0;  // about 100 px on a trackpad doubles Q
} // namespace

CurveView::CurveView (juce::AudioProcessorValueTreeState& apvts, std::function<double()> sampleRate)
    : sampleRate_ (std::move (sampleRate))
{
    for (int b = 0; b < ids::kNumBands; ++b)
    {
        auto& r = raw_[static_cast<std::size_t> (b)];
        r.on = apvts.getRawParameterValue (ids::bandParamId (b, ids::kOn));
        r.type = apvts.getRawParameterValue (ids::bandParamId (b, ids::kType));
        r.freq = apvts.getRawParameterValue (ids::bandParamId (b, ids::kFreq));
        r.q = apvts.getRawParameterValue (ids::bandParamId (b, ids::kQ));
        r.gain = apvts.getRawParameterValue (ids::bandParamId (b, ids::kGain));

        const auto parameter = [&apvts, b] (std::string_view suffix) -> juce::RangedAudioParameter&
        { return *apvts.getParameter (ids::bandParamId (b, suffix)); };
        controls_[static_cast<std::size_t> (b)].reset (new Controls { HeldParameter (parameter (ids::kOn)), HeldParameter (parameter (ids::kFreq)),
                                                                      HeldParameter (parameter (ids::kQ)), HeldParameter (parameter (ids::kGain)) });
    }
    readout_.setComponentID ("curve_readout");
    readout_.setFont (juce::FontOptions (13.0f));
    readout_.setJustificationType (juce::Justification::centredRight);
    readout_.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (readout_);
    last_ = snapshot();
    showReadout();
    startTimerHz (30);
}

CurveView::~CurveView() = default;

std::array<float, 21> CurveView::snapshot() const noexcept
{
    std::array<float, 21> s {};
    std::size_t i = 0;
    for (const auto& r : raw_)
    {
        s[i++] = r.on->load();
        s[i++] = r.type->load();
        s[i++] = r.freq->load();
        s[i++] = r.q->load();
        s[i++] = r.gain->load();
    }
    s[i] = sampleRate_ ? static_cast<float> (sampleRate_()) : 0.0f;  // the curve depends on it too
    return s;
}

std::array<sdeq::CurveBand, 4> CurveView::currentBands() const noexcept
{
    std::array<sdeq::CurveBand, 4> bands {};
    for (std::size_t b = 0; b < bands.size(); ++b)
    {
        sdeq::BandParamValues v;
        v.on = raw_[b].on->load();
        v.type = raw_[b].type->load();
        v.freqHz = raw_[b].freq->load();
        v.q = raw_[b].q->load();
        v.gainDb = raw_[b].gain->load();
        bands[b] = sdeq::toCurveBand (v);
    }
    return bands;
}

double CurveView::responseDbAt (double freqHz) const
{
    return sdeq::combinedResponseDb (currentBands(), sampleRate(), freqHz);
}

double CurveView::liveResponseDbAt (double freqHz) const
{
    return sdeq::combinedResponseDb (sdeq::withReductions (currentBands(), cutsDb_), sampleRate(), freqHz);
}

void CurveView::setReductions (const std::array<double, 4>& cutsDb)
{
    // Rounded, so a cut that only trembles draws nothing and one that ends returns to exactly 0.
    bool changed = false;
    for (std::size_t b = 0; b < cutsDb.size(); ++b)
    {
        const double cut = raw_[b].on->load() >= 0.5f ? kCutStepDb * std::round (cutsDb[b] / kCutStepDb) : 0.0;
        changed = changed || std::abs (cut - cutsDb_[b]) > 0.5 * kCutStepDb;
        cutsDb_[b] = cut;
    }
    if (changed)
        repaint();
}

void CurveView::setSelectedBand (int band0to3)
{
    selected_ = band0to3;
    showReadout();
    repaint();
}

void CurveView::showReadout()
{
    using sdeq::ui::formatValue;
    using sdeq::ui::Unit;
    const auto& band = raw_[static_cast<std::size_t> (selected_)];
    readout_.setText ("Band " + juce::String (selected_ + 1) + (band.on->load() >= 0.5f ? "" : " (off)")
                          + "   " + formatValue (Unit::Hz, band.freq->load())
                          + "   " + formatValue (Unit::Db, band.gain->load())
                          + "   Q " + formatValue (Unit::Plain, band.q->load()),
                      juce::dontSendNotification);
}

void CurveView::resized()
{
    readout_.setBounds (getLocalBounds().reduced (6, 4).removeFromTop (18).removeFromRight (340));
}

void CurveView::timerCallback()
{
    if (juce::Time::getMillisecondCounterHiRes() - lastScrollMs_ >= kScrollEndsAfterMs)
        endScroll();
    showChanges();
}

void CurveView::showChanges()
{
    const auto now = snapshot();
    bool changed = false;
    for (std::size_t i = 0; i < now.size(); ++i)
        changed = changed || ! juce::exactlyEqual (now[i], last_[i]);
    if (changed)
    {
        last_ = now;
        showReadout();
        repaint();
    }
}

sdeq::CurveGeometry CurveView::geometry() const noexcept
{
    const auto area = getLocalBounds().toDouble().reduced (1.0);
    return { area.getX(), area.getY(), area.getWidth(), area.getHeight() };
}

// The point a press at this position means. The selected one lies on top of the others.
std::optional<int> CurveView::pointAt (juce::Point<float> position) const
{
    const auto graph = geometry();
    const auto bands = currentBands();
    const auto distance = [&] (int band)
    {
        const auto at = graph.pointOf (bands[static_cast<std::size_t> (band)]);
        return position.getDistanceFrom (juce::Point<double> (at.x, at.y).toFloat());
    };
    if (distance (selected_) <= kSelectedPointRadius)
        return selected_;
    int nearest = 0;
    for (int b = 1; b < ids::kNumBands; ++b)
        if (distance (b) < distance (nearest))
            nearest = b;
    return distance (nearest) <= kGrabRadius ? std::optional (nearest) : std::nullopt;
}

void CurveView::select (int band0to3)
{
    if (onBandSelected)
        onBandSelected (band0to3);
}

void CurveView::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (pointAt (e.position) ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void CurveView::mouseDown (const juce::MouseEvent& e)
{
    endDrag();  // in case the last release never arrived
    drag_.reset();
    const auto band = pointAt (e.position);
    if (! band || ! e.mods.isLeftButtonDown())
        return;
    const auto setting = currentBands()[static_cast<std::size_t> (*band)];
    const auto centre = geometry().pointOf (setting);
    drag_ = Drag { *band, juce::Point<double> (centre.x, centre.y).toFloat() - e.position, setting.freqHz };
    select (*band);
}

void CurveView::mouseDrag (const juce::MouseEvent& e)
{
    if (! drag_ || (! drag_->moving && ! sdeq::ui::isDrag (e)))
        return;
    drag_->moving = true;
    const auto band = static_cast<std::size_t> (drag_->band);
    const auto to = (e.position + drag_->toCentre).toDouble();
    const auto setting = geometry().settingAt (currentBands()[band].type, to.x, to.y);
    auto& controls = *controls_[band];
    controls.freq.hold();
    controls.gain.hold();
    // Straight up or down keeps the frequency exactly, free of rounding through pixels.
    const bool sameX = juce::exactlyEqual (e.position.x, e.mouseDownPosition.x);
    controls.freq.set (sameX ? drag_->freqHz : setting.freqHz);
    controls.gain.set (setting.gainDb);
    showChanges();
}

void CurveView::mouseUp (const juce::MouseEvent&) { endDrag(); }

void CurveView::endDrag()
{
    if (! drag_)
        return;
    auto& controls = *controls_[static_cast<std::size_t> (drag_->band)];
    controls.freq.release();
    controls.gain.release();
}

void CurveView::mouseDoubleClick (const juce::MouseEvent&)
{
    // The second press set drag_ again. If it moved the point, it was a drag.
    if (! drag_ || drag_->moving)
        return;
    const auto band = static_cast<std::size_t> (drag_->band);
    auto& on = controls_[band]->on;
    on.hold();
    on.set (raw_[band].on->load() >= 0.5f ? 0.0 : 1.0);
    on.release();
    showChanges();
}

void CurveView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const auto band = pointAt (e.position);
    if (! band || wheel.isInertial)
        return;
    auto& q = controls_[static_cast<std::size_t> (*band)]->q;
    if (! q.isHeld())
        endScroll();  // another band's
    select (*band);
    q.hold();
    lastScrollMs_ = juce::Time::getMillisecondCounterHiRes();
    const double up = wheel.isReversed ? -wheel.deltaY : wheel.deltaY;
    q.set (raw_[static_cast<std::size_t> (*band)].q->load() * std::exp2 (kQDoublingsPerScroll * up));
    showChanges();
}

void CurveView::endScroll()
{
    for (auto& controls : controls_)
        controls->q.release();
}

void CurveView::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced (1.0f);
    const auto graph = geometry();
    g.setColour (juce::Colour (0xff15171a));
    g.fillRoundedRectangle (area, 4.0f);

    const auto xOf = [&graph] (double hz) { return static_cast<float> (graph.xOf (hz)); };
    const auto yOf = [&graph] (double db) { return static_cast<float> (graph.yOf (db)); };

    g.setColour (juce::Colours::white.withAlpha (0.08f));
    // 1-9 grid lines per decade.
    for (const double decade : { 10.0, 100.0, 1000.0, 10000.0 })
        for (int i = 1; i <= 9; ++i)
            if (const double hz = decade * i; hz > kFrequencyScale.lo && hz < kFrequencyScale.hi)
                g.drawVerticalLine (juce::roundToInt (xOf (hz)), area.getY(), area.getBottom());
    for (const double db : { -20.0, -10.0, 10.0, 20.0 })
        g.drawHorizontalLine (juce::roundToInt (yOf (db)), area.getX(), area.getRight());
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.drawHorizontalLine (juce::roundToInt (yOf (0.0)), area.getX(), area.getRight());

    g.setColour (juce::Colours::white.withAlpha (0.5f));
    g.setFont (11.0f);
    // Labels sit just under the 0 dB line, at the frequencies Logic's Channel EQ marks.
    const std::array<std::pair<double, const char*>, 20> marks { {
        { 20.0, "20" }, { 30.0, "30" }, { 40.0, "40" }, { 50.0, "50" }, { 60.0, "60" }, { 80.0, "80" }, { 100.0, "100" },
        { 200.0, "200" }, { 300.0, "300" }, { 400.0, "400" }, { 500.0, "500" }, { 800.0, "800" }, { 1000.0, "1k" },
        { 2000.0, "2k" }, { 3000.0, "3k" }, { 4000.0, "4k" }, { 6000.0, "6k" }, { 8000.0, "8k" }, { 10000.0, "10k" },
        { 20000.0, "20k" } } };
    for (const auto& [hz, text] : marks)
    {
        const float x = juce::jlimit (area.getX() + 12.0f, area.getRight() - 14.0f, xOf (hz));
        g.drawText (text, juce::Rectangle<float> (x - 15.0f, yOf (0.0) + 2.0f, 30.0f, 12.0f), juce::Justification::centred);
    }
    for (const double db : { 20.0, 10.0, 0.0, -10.0, -20.0 })
        g.drawText ((db > 0.0 ? "+" : "") + juce::String (juce::roundToInt (db)) + " dB",
                    juce::Rectangle<float> (area.getX() + 4.0f, yOf (db) - 13.0f, 44.0f, 12.0f), juce::Justification::left);

    // Beyond +-30 dB a line leaves the graph: clipped, because bending it along the edge would also
    // bend the last visible piece.
    g.saveState();
    g.reduceClipRegion (area.toNearestInt());
    const auto bands = currentBands();
    const auto addLine = [&] (juce::Path& path, const std::vector<sdeq::CurvePoint>& points, bool startNew)
    {
        for (const auto& p : points)
        {
            const juce::Point<float> at (area.getX() + static_cast<float> (p.x), yOf (p.db));
            if (std::exchange (startNew, false))
                path.startNewSubPath (at);
            else
                path.lineTo (at);
        }
    };

    const auto live = sdeq::curvePoints (sdeq::withReductions (bands, cutsDb_), sampleRate(), area.getWidth());
    juce::Path liveLine;
    addLine (liveLine, live, true);
    if (std::any_of (cutsDb_.begin(), cutsDb_.end(), [] (double cut) { return cut > 0.0; }))
    {
        if (const auto now = snapshot(); setting_.madeFrom != now || ! juce::exactlyEqual (setting_.width, area.getWidth()))
        {
            setting_ = { now, area.getWidth(), sdeq::curvePoints (bands, sampleRate(), area.getWidth()), {} };
            std::reverse (setting_.points.begin(), setting_.points.end());
            juce::Path line;
            addLine (line, setting_.points, true);
            const float dashes[] { 5.0f, 4.0f };
            juce::PathStrokeType (1.5f).createDashedStroke (setting_.dashes, line, dashes, 2);
        }

        auto between = liveLine;
        addLine (between, setting_.points, false);
        between.closeSubPath();
        g.setColour (sdeq::ui::curveColour().withAlpha (0.18f));
        g.fillPath (between);

        g.setColour (juce::Colours::white.withAlpha (0.75f));
        g.fillPath (setting_.dashes);
    }
    g.setColour (sdeq::ui::curveColour());
    g.strokePath (liveLine, juce::PathStrokeType (2.0f));
    g.restoreState();

    // The points stay at the settings while the curve moves. The selected one is drawn last, on top.
    for (std::size_t i = 1; i <= bands.size(); ++i)
    {
        const auto b = (static_cast<std::size_t> (selected_) + i) % bands.size();
        const bool selected = static_cast<int> (b) == selected_;
        const auto centre = graph.pointOf (bands[b]);
        const float radius = selected ? kSelectedPointRadius : kPointRadius;
        const auto circle = juce::Rectangle<float> (2.0f * radius, 2.0f * radius)
                                .withCentre (juce::Point<double> (centre.x, centre.y).toFloat());
        const auto colour = sdeq::ui::bandColour (b);
        g.setColour (bands[b].on ? colour : juce::Colour (0xff15171a));
        g.fillEllipse (circle);
        g.setColour (bands[b].on && selected ? juce::Colours::white : colour);
        g.drawEllipse (circle, 1.5f);
        g.setColour (bands[b].on ? juce::Colours::black : colour);
        g.setFont (juce::FontOptions (selected ? 13.0f : 11.0f, juce::Font::bold));
        g.drawText (juce::String (b + 1), circle, juce::Justification::centred);
    }
}
