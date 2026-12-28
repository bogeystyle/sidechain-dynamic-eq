// Band enable/disable fade (F1-F4): bounded steps at a tone PEAK (not a zero crossing, where a
// hard switch would pass too), bit-exact hard behavior at fade 0, no reset on a mid-fade re-enable.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <numbers>
#include <vector>

#include "dsp/DynamicEqEngine.h"

namespace {

using sdeq::dsp::BandParams;
using sdeq::dsp::DynamicEqEngine;
using sdeq::dsp::FilterType;

constexpr double kFs = 48000.0;
constexpr double kPi = std::numbers::pi;
using Chans = std::vector<std::vector<float>>;

struct Toggle
{
    int at;
    bool on;
};

// 0.9 cosine at 1 kHz: samples 24000, 48000 (and 24120) are tone peaks.
Chans cosTone (int n, double hz = 1000.0)
{
    Chans c (2, std::vector<float> (static_cast<std::size_t> (n)));
    for (int i = 0; i < n; ++i)
        for (auto& ch : c)
            ch[static_cast<std::size_t> (i)] = static_cast<float> (0.9 * std::cos (2.0 * kPi * hz * i / kFs));
    return c;
}

BandParams staticBand (bool on)
{
    BandParams p;
    p.enabled = on;
    p.type = FilterType::Bell;
    p.freqHz = 1000.0;
    p.q = 1.0;
    p.gainDb = -12.0;
    p.maxCutDb = 0.0; // no dynamic reduction: a plain -12 dB bell
    return p;
}

BandParams dynamicBand (bool on)
{
    BandParams p;
    p.enabled = on;
    p.type = FilterType::Bell;
    p.freqHz = 1000.0;
    p.q = 1.0;
    p.gainDb = 0.0;
    p.thresholdDb = -30.0;
    p.ratio = 4.0;
    p.maxCutDb = 12.0;
    p.attackMs = 5.0;
    p.releaseMs = 120.0;
    return p;
}

struct Result
{
    Chans out;
    std::vector<float> gr; // band 0 reduction per sample
};

// Runs total samples in one engine, applying each toggle (setBandParams) at its sample index.
Result run (double fadeMs, BandParams base, const std::vector<Toggle>& toggles, int total, bool fadeCall = true,
            double toneHz = 1000.0)
{
    DynamicEqEngine e;
    if (fadeCall)
        e.setEnableFadeMs (fadeMs);
    e.prepare (kFs);
    BandParams p = base;
    p.enabled = true;
    e.setBandParams (0, p);
    e.snapEnableFades();

    Result r;
    r.out = cosTone (total, toneHz);
    r.gr.assign (static_cast<std::size_t> (total), 0.0f);
    std::vector<int> cuts { 0 };
    for (const auto& t : toggles)
        cuts.push_back (t.at);
    cuts.push_back (total);
    for (std::size_t s = 0; s + 1 < cuts.size(); ++s)
    {
        if (s > 0)
        {
            p.enabled = toggles[s - 1].on;
            e.setBandParams (0, p);
        }
        const int from = cuts[s];
        const int len = cuts[s + 1] - from;
        if (len <= 0)
            continue;
        std::array<float*, 2> ptrs { r.out[0].data() + from, r.out[1].data() + from };
        std::array<float*, 4> gr { r.gr.data() + from, nullptr, nullptr, nullptr };
        e.process (ptrs.data(), 2, nullptr, 0, len, gr.data());
    }
    return r;
}

float maxStep (const std::vector<float>& x, int from, int to)
{
    float m = 0.0f;
    for (int i = std::max (from, 1); i < to; ++i)
        m = std::max (m, std::abs (x[static_cast<std::size_t> (i)] - x[static_cast<std::size_t> (i - 1)]));
    return m;
}

// 5 ms ramp of a 12 dB gain change on a 0.9 tone: largest per-sample gain change is
// ln(10)/20 * 12 / 240 times the (unit-gain) amplitude.
double rampStep()
{
    return 0.9 * std::log (10.0) / 20.0 * 12.0 / 240.0;
}

float toneStep (double hz = 1000.0)
{
    return maxStep (cosTone (48000, hz)[0], 0, 48000);
}

} // namespace

TEST_CASE ("dyn band fade: fade 0 is the hard Phase 3 switch, identical with or without the call")
{
    const auto a = run (0.0, staticBand (true), { { 24000, false } }, 48000, true);
    const auto b = run (0.0, staticBand (true), { { 24000, false } }, 48000, false);
    for (std::size_t c = 0; c < 2; ++c)
        REQUIRE (std::memcmp (a.out[c].data(), b.out[c].data(), a.out[c].size() * sizeof (float)) == 0);
    const auto in = cosTone (48000);
    // Skipped from the very next sample: bit-identical to the input from the switch on.
    REQUIRE (std::memcmp (a.out[0].data() + 24000, in[0].data() + 24000, 24000 * sizeof (float)) == 0);
}

TEST_CASE ("dyn band fade: switching off a -12 dB band at a tone peak fades out within 5 ms")
{
    const auto hard = run (0.0, staticBand (true), { { 24000, false } }, 48000);
    const auto fade = run (5.0, staticBand (true), { { 24000, false } }, 48000);
    const float tone = toneStep();
    const double bound = 1.2 * tone + rampStep();
    const float hardStep = maxStep (hard.out[0], 24000, 24480);
    const float fadeStep = maxStep (fade.out[0], 24000, 24480);
    std::printf ("dyn band fade-out: hard=%.6f bound=%.6f faded=%.6f tone=%.6f\n", hardStep, bound, fadeStep, tone);
    REQUIRE (hardStep > bound); // the test can fail: a hard switch is caught
    REQUIRE (fadeStep <= bound);

    const auto in = cosTone (48000);
    REQUIRE (std::memcmp (fade.out[0].data() + 24000 + 241, in[0].data() + 24000 + 241,
                          (48000 - 24000 - 241) * sizeof (float)) == 0);
}

TEST_CASE ("dyn band fade: switching back on at a tone peak fades in and settles")
{
    // A 100 Hz cosine through a -12 dB low shelf at 1 kHz: a band that resets from zero state
    // starts as pass-through and drops 12 dB within ~10 samples (a hard step well above the
    // slow tone's own step). Samples 24000 and 48000 are tone peaks.
    BandParams shelf = staticBand (true);
    shelf.type = FilterType::LowShelf;
    shelf.q = 0.7;
    const std::vector<Toggle> t { { 24000, false }, { 48000, true } };
    const auto hard = run (0.0, shelf, t, 72000, true, 100.0);
    const auto fade = run (5.0, shelf, t, 72000, true, 100.0);
    const auto ref = run (5.0, shelf, {}, 72000, true, 100.0); // continuously on
    const float tone = toneStep (100.0);
    const double bound = 1.2 * tone + rampStep();
    const float hardStep = maxStep (hard.out[0], 48000, 48480);
    const float fadeStep = maxStep (fade.out[0], 48000, 48480);
    std::printf ("dyn band fade-in: hard=%.6f bound=%.6f faded=%.6f tone=%.6f\n", hardStep, bound, fadeStep, tone);
    REQUIRE (hardStep > bound);
    REQUIRE (fadeStep <= bound);
    for (int i = 52000; i < 72000; ++i)
        REQUIRE (std::abs (fade.out[0][static_cast<std::size_t> (i)] - ref.out[0][static_cast<std::size_t> (i)]) < 1e-3f);
}

TEST_CASE ("dyn band fade: re-enabling halfway through a fade-out does not reset the band")
{
    // Peak of the tone at 24000 (+1) and 24120 (-1); real dynamic reduction is active.
    const std::vector<Toggle> t { { 24000, false }, { 24120, true } };
    const auto hard = run (0.0, dynamicBand (true), t, 48000);
    const auto fade = run (5.0, dynamicBand (true), t, 48000);
    const float tone = toneStep();
    const double bound = 1.2 * tone + rampStep();
    const float hardStep = maxStep (hard.out[0], 24000, 24480);
    const float fadeStep = maxStep (fade.out[0], 24000, 24480);
    std::printf ("dyn band fade re-enable: hard=%.6f bound=%.6f faded=%.6f\n", hardStep, bound, fadeStep);
    REQUIRE (hardStep > bound);
    REQUIRE (fadeStep <= bound);

    const float before = fade.gr[23999];
    REQUIRE (before > 3.0f);
    for (int i = 24120; i < 24600; ++i)
        REQUIRE (fade.gr[static_cast<std::size_t> (i)] > 0.9f * before); // a reset would drop it to 0
    // It fades back to fully on: the output matches a never-toggled run once settled.
    const auto ref = run (5.0, dynamicBand (true), {}, 48000);
    REQUIRE (std::abs (fade.out[0][47000] - ref.out[0][47000]) < 1e-3f);
}

TEST_CASE ("dyn band fade: grTrace reports the reduction while fading and 0 once skipped")
{
    const auto fade = run (5.0, dynamicBand (true), { { 24000, false } }, 48000);
    REQUIRE (fade.gr[24000 + 100] > 3.0f);
    for (int i = 24000 + 241; i < 48000; ++i)
        REQUIRE (fade.gr[static_cast<std::size_t> (i)] == 0.0f);
}

TEST_CASE ("dyn band fade: a band enabled and snapped before processing starts fully on (F4)")
{
    const auto hard = run (0.0, dynamicBand (true), {}, 9600);
    const auto fade = run (5.0, dynamicBand (true), {}, 9600);
    for (std::size_t c = 0; c < 2; ++c)
        REQUIRE (std::memcmp (hard.out[c].data(), fade.out[c].data(), hard.out[c].size() * sizeof (float)) == 0);
}
