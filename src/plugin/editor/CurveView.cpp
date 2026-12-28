#include "plugin/editor/CurveView.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "plugin/ParamMap.h"
#include "plugin/ParameterLayout.h"
#include "plugin/editor/KnobScale.h"

namespace ids = sdeq::params;
using sdeq::ui::kFrequencyScale;

namespace {
constexpr double kRangeDb = 30.0;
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
    last_ = snapshot();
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
    return sdeq::combinedResponseDb (currentBands(), sampleRate_ ? sampleRate_() : 0.0, freqHz);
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
    g.drawText ("Static EQ (ducking not shown)", area.reduced (6.0f, 3.0f), juce::Justification::topRight);

    const auto bands = currentBands();
    const double sr = sampleRate_ ? sampleRate_() : 0.0;
    juce::Path path;
    const int steps = std::max (2, juce::roundToInt (area.getWidth() / 2.0f));
    for (int i = 0; i <= steps; ++i)
    {
        const double t = static_cast<double> (i) / static_cast<double> (steps);
        const double hz = kFrequencyScale.toValue (t);
        const double db = std::clamp (sdeq::combinedResponseDb (bands, sr, hz), -kRangeDb, kRangeDb);
        const float x = area.getX() + area.getWidth() * static_cast<float> (t);
        if (i == 0)
            path.startNewSubPath (x, yOf (db));
        else
            path.lineTo (x, yOf (db));
    }
    g.setColour (juce::Colour (0xff4fc3f7));
    g.strokePath (path, juce::PathStrokeType (2.0f));

    const std::array<juce::Colour, 4> colours { juce::Colour (0xffef5350), juce::Colour (0xffffb74d),
                                                juce::Colour (0xff81c784), juce::Colour (0xffba68c8) };
    for (std::size_t b = 0; b < bands.size(); ++b)
    {
        if (! bands[b].on)
            continue;
        const double hz = std::clamp (bands[b].freqHz, kFrequencyScale.lo, kFrequencyScale.hi);
        const double db = std::clamp (sdeq::markerDb (bands[b]), -kRangeDb, kRangeDb);
        g.setColour (colours[b]);
        g.fillEllipse (xOf (hz) - 5.0f, yOf (db) - 5.0f, 10.0f, 10.0f);
    }
}
