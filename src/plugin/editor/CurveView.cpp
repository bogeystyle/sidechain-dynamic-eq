#include "plugin/editor/CurveView.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "plugin/ParamMap.h"
#include "plugin/ParameterLayout.h"
#include "plugin/editor/BandColours.h"
#include "plugin/editor/KnobScale.h"
#include "plugin/editor/ValueFormat.h"

namespace ids = sdeq::params;
using sdeq::ui::kFrequencyScale;

namespace {
constexpr double kRangeDb = 30.0;
constexpr double kCutStepDb = 0.05;  // a third of a pixel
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

void CurveView::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colour (0xff15171a));
    g.fillRoundedRectangle (area, 4.0f);

    const auto xOf = [&] (double hz) { return area.getX() + area.getWidth() * static_cast<float> (kFrequencyScale.toProportion (hz)); };
    const auto yOf = [&] (double db) { return area.getY() + area.getHeight() * static_cast<float> ((kRangeDb - db) / (2.0 * kRangeDb)); };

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
        const double hz = std::clamp (bands[b].freqHz, kFrequencyScale.lo, kFrequencyScale.hi);
        const double db = std::clamp (sdeq::markerDb (bands[b]), -kRangeDb, kRangeDb);
        const float radius = selected ? 10.0f : 7.5f;
        const auto circle = juce::Rectangle<float> (2.0f * radius, 2.0f * radius).withCentre ({ xOf (hz), yOf (db) });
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
