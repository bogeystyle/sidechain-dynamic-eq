// The live curve against the plugin's real output, and what makes it redraw.

#include "plugin_signals.h"

#include <array>
#include <complex>
#include <memory>

#include "plugin/editor/BandColours.h"
#include "plugin/editor/CurveView.h"

namespace {

using namespace sdeq::test;
namespace ids = sdeq::params;

constexpr double kFs = 48000.0;
constexpr int kWindow = 9600;  // every multiple of 5 Hz fits a whole number of cycles

struct BandSetup
{
    int band;
    float type, freq, q, gain, threshold, ratio, maxCut;
};

void set (SidechainEQAudioProcessor& p, const BandSetup& s)
{
    const auto put = [&] (std::string_view suffix, float v) { setParam (p, ids::bandParamId (s.band, suffix), v); };
    put (ids::kOn, 1.0f);
    put (ids::kKey, 1.0f);
    put (ids::kType, s.type);
    put (ids::kFreq, s.freq);
    put (ids::kQ, s.q);
    put (ids::kGain, s.gain);
    put (ids::kThresh, s.threshold);
    put (ids::kRatio, s.ratio);
    put (ids::kMaxCut, s.maxCut);
    put (ids::kRelease, 1000.0f);
}

double levelDb (const std::vector<float>& x, double hz)
{
    std::complex<double> sum;
    for (std::size_t i = 0; i < x.size(); ++i)
        sum += static_cast<double> (x[i]) * std::polar (1.0, -2.0 * std::numbers::pi * hz * static_cast<double> (i) / kFs);
    return 20.0 * std::log10 (std::abs (sum));
}

// Plays a steady key until every band has settled, then compares the curve with the gain a quiet
// tone really gets at each frequency.
void requireCurveMatchesAudio (const std::vector<BandSetup>& setups, const std::vector<float>& key)
{
    for (const double hz : { 60.0, 200.0, 500.0, 900.0, 1000.0, 1100.0, 2000.0, 5000.0, 12000.0 })
    {
        SidechainEQAudioProcessor p;
        setLayout (p, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
        for (const auto& s : setups)
            set (p, s);
        prepareProcessor (p, kFs, 480);
        CurveView curve (p.getAPVTS(), [&p] { return p.getSampleRate(); });

        const int length = static_cast<int> (key.size());
        const auto tone = cosine (hz, 0.05f, kFs, length);
        const auto audio = join ({ tone, tone }, { key, key });
        processInBlocks (p, slice (audio, 0, length - kWindow), 480);
        p.uiBus().takeMeters();
        const auto out = processInBlocks (p, slice (audio, length - kWindow, length), 480);
        const auto reading = p.uiBus().takeMeters();
        std::array<double, 4> cuts {};
        for (std::size_t b = 0; b < 4; ++b)
            cuts[b] = reading.bands[b].reductionDb;
        for (const auto& s : setups)
            REQUIRE (cuts[static_cast<std::size_t> (s.band)] > 3.0);
        curve.setReductions (cuts);

        const double measured = levelDb (out[0], hz) - levelDb (slice (audio, length - kWindow, length)[0], hz);
        CAPTURE (hz, measured, curve.liveResponseDbAt (hz), curve.responseDbAt (hz));
        CHECK (std::abs (curve.liveResponseDbAt (hz) - measured) < 0.2);
    }
}

struct Repaints : juce::CachedComponentImage
{
    explicit Repaints (int& n) : count (n) {}
    void paint (juce::Graphics&) override {}
    bool invalidateAll() override { ++count; return false; }
    bool invalidate (const juce::Rectangle<int>&) override { ++count; return false; }
    void releaseResources() override {}
    int& count;
};

juce::Image draw (CurveView& curve) { return curve.createComponentSnapshot (curve.getLocalBounds(), true, 1.0f); }

bool same (const juce::Image& a, const juce::Image& b)
{
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (a.getPixelAt (x, y) != b.getPixelAt (x, y))
                return false;
    return true;
}

} // namespace

TEST_CASE ("plugin_curve: the live curve is the gain the audio gets, bell")
{
    PluginFixture fx;
    // Held at its 9 dB limit.
    requireCurveMatchesAudio ({ { 2, 0.0f, 1000.0f, 2.0f, 3.0f, -60.0f, 4.0f, 9.0f } }, cosine (1000.0, 0.5f, kFs, 48000));
}

TEST_CASE ("plugin_curve: the live curve is the gain the audio gets, shelves")
{
    PluginFixture fx;
    // Both below their limit, so the cut comes from the key's level.
    requireCurveMatchesAudio ({ { 0, 1.0f, 900.0f, 0.8f, 0.0f, -20.0f, 3.0f, 24.0f } }, cosine (900.0, 0.5f, kFs, 48000));
    requireCurveMatchesAudio ({ { 3, 2.0f, 1100.0f, 0.8f, 4.0f, -20.0f, 3.0f, 24.0f } }, cosine (1100.0, 0.5f, kFs, 48000));
}

TEST_CASE ("plugin_curve: the live curve is the gain the audio gets, two bands at different depths")
{
    PluginFixture fx;
    auto key = cosine (500.0, 0.3f, kFs, 48000);
    const auto high = cosine (5000.0, 0.3f, kFs, 48000);
    for (std::size_t i = 0; i < key.size(); ++i)
        key[i] += high[i];
    requireCurveMatchesAudio ({ { 1, 0.0f, 500.0f, 1.0f, 0.0f, -60.0f, 4.0f, 12.0f }, { 2, 0.0f, 5000.0f, 3.0f, 2.0f, -60.0f, 4.0f, 5.0f } }, key);
}

TEST_CASE ("plugin_curve: the curve redraws when a cut visibly changes, and only then")
{
    PluginFixture fx;
    SidechainEQAudioProcessor p;
    setParam (p, "b1_on", 1.0f);
    CurveView curve (p.getAPVTS(), [] { return 48000.0; });
    curve.setSize (944, 354);
    curve.setVisible (true);
    int count = 0;
    curve.setCachedComponentImage (new Repaints (count));

    curve.setReductions ({ 6.0, 0.0, 0.0, 0.0 });
    REQUIRE (count == 1);
    curve.setReductions ({ 6.0, 0.0, 0.0, 0.0 });
    curve.setReductions ({ 6.01, 0.0, 0.0, 0.0 });
    REQUIRE (count == 1);
    curve.setReductions ({ 6.2, 0.0, 0.0, 0.0 });
    REQUIRE (count == 2);
    curve.setReductions ({ 0.0, 0.0, 0.0, 0.0 });
    REQUIRE (count == 3);
    REQUIRE (curve.liveResponseDbAt (100.0) == curve.responseDbAt (100.0));
    curve.setReductions ({ 0.0, 9.0, 0.0, 0.0 });  // band 2 is off: nothing on the graph moves
    REQUIRE (count == 3);
}

TEST_CASE ("plugin_curve: while a band cuts, the live line dips and the setting stays visible")
{
    PluginFixture fx;
    SidechainEQAudioProcessor p;
    setParam (p, "b2_on", 1.0f);
    setParam (p, "b2_freq", 1500.0f);
    setParam (p, "b2_gain", 14.0f);
    CurveView curve (p.getAPVTS(), [] { return 48000.0; });
    curve.setSize (944, 354);
    const auto resting = draw (curve);
    curve.setReductions ({ 0.0, 12.0, 0.0, 0.0 });
    const auto cutting = draw (curve);
    REQUIRE_FALSE (same (resting, cutting));

    // Beside the band's point, clear of its number.
    const double hz = 1800.0;
    const int x = juce::roundToInt (1.0 + 942.0 * sdeq::ui::kFrequencyScale.toProportion (hz));
    const auto brightest = [&] (const juce::Image& image, double db)
    {
        const int y = juce::roundToInt (1.0 + 352.0 * (30.0 - db) / 60.0);
        float most = 0.0f;
        for (int dx = 0; dx < 14; ++dx)  // longer than a gap in a dashed line
            for (int dy = -1; dy <= 1; ++dy)
                most = std::max (most, image.getPixelAt (x + dx, y + dy).getBrightness());
        return most;
    };
    const double setting = curve.responseDbAt (hz), live = curve.liveResponseDbAt (hz);
    REQUIRE (setting - live > 6.0);
    REQUIRE (brightest (cutting, live) > 0.8f);
    REQUIRE (brightest (resting, live) < 0.6f);
    REQUIRE (brightest (cutting, setting) > 0.6f);
    REQUIRE (brightest (cutting, 0.5 * (setting + live)) < 0.6f);

    curve.setReductions ({});
    REQUIRE (same (draw (curve), resting));
}
