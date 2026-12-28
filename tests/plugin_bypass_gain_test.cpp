// Global bypass (crossfade to an exact dry copy, host bypass parameter) and output gain.

#include "plugin_test_helpers.h"

#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace {

using namespace sdeq::test;
namespace ids = sdeq::params;

constexpr double kFs = 48000.0;
constexpr double kPi = 3.14159265358979323846;
constexpr int kRamp = 480 + 16;  // 10 ms crossfade plus one control tick

Planar makeTone (int channels, int n, float amp, double hz, bool cosine = false)
{
    Planar p (static_cast<std::size_t> (channels), std::vector<float> (static_cast<std::size_t> (n)));
    for (int i = 0; i < n; ++i)
    {
        const double ph = 2.0 * kPi * hz * i / kFs;
        for (auto& ch : p)
            ch[static_cast<std::size_t> (i)] = amp * static_cast<float> (cosine ? std::cos (ph) : std::sin (ph));
    }
    return p;
}

Planar slice (const Planar& p, int from, int to)
{
    Planar r;
    for (const auto& ch : p)
        r.emplace_back (ch.begin() + from, ch.begin() + to);
    return r;
}

void append (Planar& dst, const Planar& src)
{
    for (std::size_t c = 0; c < dst.size(); ++c)
        dst[c].insert (dst[c].end(), src[c].begin(), src[c].end());
}

void prepareStereo (SidechainEQAudioProcessor& p)
{
    setLayout (p, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled());
    prepareProcessor (p, kFs, 480);
}

void cutBand1 (SidechainEQAudioProcessor& p)
{
    setParam (p, ids::bandParamId (0, ids::kOn), 1.0f);
    setParam (p, ids::bandParamId (0, ids::kFreq), 1000.0f);
    setParam (p, ids::bandParamId (0, ids::kGain), -12.0f);
}

bool sameBits (const std::vector<float>& a, int aFrom, const std::vector<float>& b, int bFrom, int n)
{
    return std::memcmp (a.data() + aFrom, b.data() + bFrom, static_cast<std::size_t> (n) * sizeof (float)) == 0;
}

double rmsDb (const std::vector<float>& x, int from, int to)
{
    double sum = 0.0;
    for (int i = from; i < to; ++i)
        sum += static_cast<double> (x[static_cast<std::size_t> (i)]) * x[static_cast<std::size_t> (i)];
    return 10.0 * std::log10 (sum / (to - from));
}

int peakIndex (const std::vector<float>& x)
{
    return static_cast<int> (std::max_element (x.begin(), x.end(),
                                               [] (float a, float b) { return std::abs (a) < std::abs (b); }) - x.begin());
}

} // namespace

TEST_CASE ("plugin_bypass_gain: the host bypass parameter is the bypass parameter")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    auto* bp = dynamic_cast<juce::AudioProcessorParameterWithID*> (proc.getBypassParameter());
    REQUIRE (bp != nullptr);
    REQUIRE (bp->paramID == "bypass");
}

TEST_CASE ("plugin_bypass_gain: settled bypass is bit-identical to the input and un-bypass returns to wet")
{
    PluginFixture fx;
    constexpr int seg = 9600;
    const auto in = makeTone (2, 3 * seg, 0.5f, 1000.0);

    SidechainEQAudioProcessor a, b;  // a toggles bypass, b never does
    for (auto* p : { &a, &b })
    {
        prepareStereo (*p);
        cutBand1 (*p);
    }

    auto outA = processInBlocks (a, slice (in, 0, seg), 480);
    auto outB = processInBlocks (b, slice (in, 0, seg), 480);
    setParam (a, ids::toJuceString (ids::kBypass), 1.0f);
    append (outA, processInBlocks (a, slice (in, seg, 2 * seg), 480));
    append (outB, processInBlocks (b, slice (in, seg, 2 * seg), 480));
    setParam (a, ids::toJuceString (ids::kBypass), 0.0f);
    append (outA, processInBlocks (a, slice (in, 2 * seg, 3 * seg), 480));
    append (outB, processInBlocks (b, slice (in, 2 * seg, 3 * seg), 480));

    for (std::size_t c = 0; c < 2; ++c)
    {
        REQUIRE (sameBits (outA[c], 0, outB[c], 0, seg));
        REQUIRE (! sameBits (outB[c], seg, in[c], seg, seg));  // the wet path really differs from dry
        REQUIRE (sameBits (outA[c], seg + kRamp, in[c], seg + kRamp, seg - kRamp));
        REQUIRE (sameBits (outA[c], 2 * seg + kRamp, outB[c], 2 * seg + kRamp, seg - kRamp));
    }
}

TEST_CASE ("plugin_bypass_gain: the bypass crossfade step is bounded by a linear 10 ms ramp")
{
    PluginFixture fx;
    constexpr int seg = 9600;
    // Cosine: sample seg is a peak, where wet and dry differ most. A sine is 0 there, so even a
    // hard switch would pass.
    const auto in = makeTone (2, 2 * seg, 0.5f, 1000.0, true);

    SidechainEQAudioProcessor a, b;
    for (auto* p : { &a, &b })
    {
        prepareStereo (*p);
        cutBand1 (*p);
    }
    auto outA = processInBlocks (a, slice (in, 0, seg), 480);
    auto wet = processInBlocks (b, slice (in, 0, seg), 480);
    setParam (a, ids::toJuceString (ids::kBypass), 1.0f);
    append (outA, processInBlocks (a, slice (in, seg, 2 * seg), 480));
    append (wet, processInBlocks (b, slice (in, seg, 2 * seg), 480));

    const auto& y = outA[0];
    double stepWet = 0.0, stepDry = 0.0, maxDiff = 0.0, stepOut = 0.0;
    for (int i = seg; i < seg + kRamp + 16; ++i)
    {
        const auto at = [i] (const std::vector<float>& v, int d) { return static_cast<double> (v[static_cast<std::size_t> (i - d)]); };
        stepWet = std::max (stepWet, std::abs (at (wet[0], 0) - at (wet[0], 1)));
        stepDry = std::max (stepDry, std::abs (at (in[0], 0) - at (in[0], 1)));
        maxDiff = std::max (maxDiff, std::abs (at (in[0], 0) - at (wet[0], 0)));
        stepOut = std::max (stepOut, std::abs (at (y, 0) - at (y, 1)));
    }
    const double bound = std::max (stepWet, stepDry) + maxDiff / (0.010 * kFs) + 1e-6;
    REQUIRE (stepOut <= bound);
}

TEST_CASE ("plugin_bypass_gain: output gain of +6 dB and -12 dB scales a settled tone accurately")
{
    PluginFixture fx;
    for (const float gainDb : { 6.0f, -12.0f })
    {
        SidechainEQAudioProcessor proc;
        prepareStereo (proc);
        const auto in = makeTone (2, 52800, 0.5f, 1000.0);
        auto out = processInBlocks (proc, slice (in, 0, 4800), 480);
        setParam (proc, ids::toJuceString (ids::kOutputGain), gainDb);
        append (out, processInBlocks (proc, slice (in, 4800, 52800), 480));
        const double measured = rmsDb (out[0], 40800, 52800) - rmsDb (in[0], 40800, 52800);
        INFO ("gain " << gainDb << " measured " << measured);
        REQUIRE (std::abs (measured - static_cast<double> (gainDb)) <= 0.01);
    }
}

TEST_CASE ("plugin_bypass_gain: an impulse keeps its sample index bypassed, not bypassed and with gain")
{
    PluginFixture fx;
    for (int mode = 0; mode < 3; ++mode)
    {
        SidechainEQAudioProcessor proc;
        prepareStereo (proc);
        if (mode == 0)
            setParam (proc, ids::toJuceString (ids::kBypass), 1.0f);
        if (mode == 2)
            setParam (proc, ids::toJuceString (ids::kOutputGain), 6.0f);
        Planar in (2, std::vector<float> (4800, 0.0f));
        in[0][1000] = 0.5f;
        in[1][1000] = 0.5f;
        const auto out = processInBlocks (proc, in, 480);
        REQUIRE (peakIndex (out[0]) == 1000);
        REQUIRE (peakIndex (out[1]) == 1000);
    }
}

TEST_CASE ("plugin_bypass_gain: a NaN in the input cannot leak into a fully bypassed output")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    prepareStereo (proc);
    cutBand1 (proc);
    setParam (proc, ids::toJuceString (ids::kBypass), 1.0f);

    auto in = makeTone (2, 4800, 0.5f, 1000.0);
    for (int i = 500; i < 520; ++i)
        in[0][static_cast<std::size_t> (i)] = std::numeric_limits<float>::quiet_NaN();
    const auto out = processInBlocks (proc, in, 480);
    for (std::size_t c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < in[c].size(); ++i)
            if (std::isfinite (in[c][i]))
            {
                REQUIRE (std::isfinite (out[c][i]));
                REQUIRE (out[c][i] == in[c][i]);
            }
}

// The engine cleans NaN, so a NaN main input never reaches the crossfade. A NaN key with
// Monitor = Sidechain does: the wet signal is NaN while the dry one is finite.
TEST_CASE ("plugin_bypass_gain: a NaN wet signal cannot leak into a fully bypassed output")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
    prepareProcessor (proc, kFs, 480);
    setParam (proc, ids::toJuceString (ids::kMonitor), 1.0f);

    auto in = makeTone (4, 4800, 0.5f, 1000.0);
    for (std::size_t c = 2; c < 4; ++c)
        std::fill (in[c].begin(), in[c].end(), std::numeric_limits<float>::quiet_NaN());

    // Not bypassed, the monitor no longer passes the NaN key through (IN-01).
    const auto wet = processInBlocks (proc, in, 480);
    REQUIRE (std::isfinite (wet[0][100]));

    prepareProcessor (proc, kFs, 480);
    setParam (proc, ids::toJuceString (ids::kBypass), 1.0f);
    const auto out = processInBlocks (proc, in, 480);
    for (std::size_t c = 0; c < 2; ++c)
        REQUIRE (sameBits (out[c], 0, in[c], 0, 4800));
}

TEST_CASE ("plugin_bypass_gain: reset keeps every parameter value and the next block is finite")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    prepareStereo (proc);
    cutBand1 (proc);
    setParam (proc, ids::toJuceString (ids::kOutputGain), 3.0f);
    setParam (proc, ids::bandParamId (1, ids::kFreq), 2500.0f);
    const auto in = makeTone (2, 4800, 0.5f, 1000.0);
    (void) processInBlocks (proc, in, 480);

    const auto& all = proc.getParameters();
    std::vector<float> before;
    for (auto* p : all)
        before.push_back (p->getValue());

    proc.reset();

    for (int i = 0; i < all.size(); ++i)
        REQUIRE (all[i]->getValue() == before[static_cast<std::size_t> (i)]);
    const auto out = processInBlocks (proc, in, 480);
    for (const auto& ch : out)
        for (const float s : ch)
            REQUIRE (std::isfinite (s));
}

TEST_CASE ("plugin_bypass_gain: output gain and bypass set after prepareToPlay apply at the first sample")
{
    PluginFixture fx;
    const auto in = makeTone (2, 480, 0.5f, 1000.0, true);

    {
        SidechainEQAudioProcessor proc;
        prepareStereo (proc);
        setParam (proc, ids::toJuceString (ids::kOutputGain), 6.0f);
        const auto out = processInBlocks (proc, in, 480);
        const double g = std::pow (10.0, 6.0 / 20.0);
        for (std::size_t c = 0; c < 2; ++c)
            for (std::size_t i = 0; i < 480; ++i)
                REQUIRE (static_cast<double> (out[c][i]) == Catch::Approx (static_cast<double> (in[c][i]) * g).margin (1e-7));
    }
    {
        SidechainEQAudioProcessor proc;
        prepareStereo (proc);
        cutBand1 (proc);
        setParam (proc, ids::toJuceString (ids::kBypass), 1.0f);
        const auto out = processInBlocks (proc, in, 480);
        for (std::size_t c = 0; c < 2; ++c)
            REQUIRE (sameBits (out[c], 0, in[c], 0, 480));
    }
}
