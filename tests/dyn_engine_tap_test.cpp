// The engine's detector tap: one band's band-passed key, copied out for listening. The reference
// is a band-pass built here, so the tap is compared with what the detector should hear and not
// with the detector itself.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

#include "dsp/DynamicEqEngine.h"
#include "dsp/Svf.h"
#include "dsp_test_utils.h"

namespace {

using sdeq::dsp::BandParams;
using sdeq::dsp::DynamicEqEngine;
using sdeq::dsp::FilterType;

using Chans = std::vector<std::vector<float>>;

constexpr double kFs = 48000.0;
constexpr std::size_t kN = 9600;

Chans noise (std::size_t channels, unsigned seed)
{
    Chans out (channels, std::vector<float> (kN));
    for (auto& ch : out)
        for (auto& s : ch)
        {
            seed = seed * 1664525u + 1013904223u;
            s = 0.5f * (static_cast<float> (seed >> 8) / 8388608.0f - 1.0f);
        }
    return out;
}

BandParams keyed (double freqHz, double q, bool enabled, bool external = true)
{
    BandParams p;
    p.enabled = enabled;
    p.freqHz = freqHz;
    p.q = q;
    p.thresholdDb = -50.0;
    p.externalKey = external;
    return p;
}

std::vector<float> bandPassed (const std::vector<float>& in, double freqHz, double q)
{
    sdeq::dsp::SvfDesign design;
    design.setup (FilterType::BandPass, kFs, freqHz, q, 0.0);
    sdeq::dsp::SvfState state;
    std::vector<float> out (in.size());
    for (std::size_t i = 0; i < in.size(); ++i)
        out[i] = static_cast<float> (sdeq::dsp::tick (design.coeffs(), state, static_cast<double> (in[i])));
    return out;
}

struct TapRun
{
    Chans main;
    Chans tap;
};

// Samples [from, to) of in and key, in blocks of 64. The tap buffers start at a marker value.
TapRun run (DynamicEqEngine& e, const Chans& in, const Chans* key, std::size_t from = 0, std::size_t to = kN)
{
    TapRun r { in, Chans (2, std::vector<float> (kN, 99.0f)) };
    for (std::size_t s = from; s < to; s += 64)
    {
        const int len = static_cast<int> (std::min<std::size_t> (64, to - s));
        std::array<float*, 2> m {};
        std::array<const float*, 2> k {};
        for (std::size_t c = 0; c < in.size(); ++c)
            m[c] = r.main[c].data() + s;
        if (key != nullptr)
            for (std::size_t c = 0; c < key->size(); ++c)
                k[c] = (*key)[c].data() + s;
        std::array<float*, 2> t { r.tap[0].data() + s, r.tap[1].data() + s };
        e.process (m.data(), static_cast<int> (in.size()), key != nullptr ? k.data() : nullptr,
                   key != nullptr ? static_cast<int> (key->size()) : 0, len, nullptr, t.data());
    }
    return r;
}

} // namespace

TEST_CASE ("dyn engine tap: an active band writes its band-passed key and the audio is unchanged")
{
    const auto in = noise (2, 1u);
    const auto key = noise (2, 2u);
    DynamicEqEngine tapped, plain;
    for (auto* e : { &tapped, &plain })
    {
        e->prepare (kFs);
        e->setBandParams (2, keyed (3000.0, 2.0, true));
    }
    tapped.setTapBand (2);

    const auto a = run (tapped, in, &key);
    const auto b = run (plain, in, &key);
    REQUIRE (a.tap[0] == bandPassed (key[0], 3000.0, 2.0));
    REQUIRE (a.tap[1] == bandPassed (key[1], 3000.0, 2.0));
    REQUIRE (a.main == b.main);
    REQUIRE (a.main != in);  // the band really was working
    REQUIRE (b.tap[0] == std::vector<float> (kN, 99.0f));  // no tapped band: buffer left alone
}

TEST_CASE ("dyn engine tap: a disabled band is still heard and the audio stays the input")
{
    const auto in = noise (2, 3u);
    const auto key = noise (2, 4u);

    SECTION ("external key")
    {
        DynamicEqEngine e;
        e.prepare (kFs);
        e.setBandParams (1, keyed (500.0, 1.0, false));
        e.setTapBand (1);
        const auto r = run (e, in, &key);
        REQUIRE (r.tap[0] == bandPassed (key[0], 500.0, 1.0));
        REQUIRE (r.tap[1] == bandPassed (key[1], 500.0, 1.0));
        REQUIRE (r.main == in);
    }
    SECTION ("internal key")
    {
        DynamicEqEngine e;
        e.prepare (kFs);
        e.setBandParams (1, keyed (500.0, 1.0, false, false));
        e.setTapBand (1);
        const auto r = run (e, in, &key);
        REQUIRE (r.tap[0] == bandPassed (in[0], 500.0, 1.0));
        REQUIRE (r.main == in);
    }
}

TEST_CASE ("dyn engine tap: a mono key fills both tap channels")
{
    const auto in = noise (2, 5u);
    const auto key = noise (1, 6u);
    DynamicEqEngine e;
    e.prepare (kFs);
    e.setBandParams (0, keyed (1000.0, 1.0, true));
    e.setTapBand (0);
    const auto r = run (e, in, &key);
    REQUIRE (r.tap[0] == bandPassed (key[0], 1000.0, 1.0));
    REQUIRE (r.tap[1] == r.tap[0]);
}

TEST_CASE ("dyn engine tap: an out-of-range band means no tap")
{
    const auto in = noise (1, 7u);
    DynamicEqEngine e;
    e.prepare (kFs);
    e.setTapBand (0);
    REQUIRE (e.tapBand() == 0);
    for (const int bad : { -1, 4, 1000 })
    {
        e.setTapBand (0);
        e.setTapBand (bad);
        REQUIRE (e.tapBand() == -1);
        REQUIRE (run (e, in, nullptr).tap[0] == std::vector<float> (kN, 99.0f));
    }
}

TEST_CASE ("dyn engine tap: listening to an idle band starts from silence, not from old audio")
{
    const auto in = noise (1, 8u);
    const Chans loud = noise (1, 9u);
    const Chans silent (1, std::vector<float> (kN, 0.0f));
    DynamicEqEngine e;
    e.prepare (kFs);
    e.setBandParams (0, keyed (100.0, 18.0, true));
    run (e, in, &loud);                                // leaves the narrow filter ringing
    e.setBandParams (0, keyed (100.0, 18.0, false));
    e.setTapBand (0);
    REQUIRE (run (e, in, &silent).tap[0] == std::vector<float> (kN, 0.0f));
}

TEST_CASE ("dyn engine tap: turning a band on or off while listening leaves the listened signal alone")
{
    const auto in = noise (2, 10u);
    const auto key = noise (2, 11u);
    DynamicEqEngine toggled, untouched;
    for (auto* e : { &toggled, &untouched })
    {
        e->setEnableFadeMs (5.0);
        e->prepare (kFs);
        e->setBandParams (0, keyed (300.0, 4.0, false));
        e->setTapBand (0);
    }
    const auto expected = run (untouched, in, &key);

    auto got = run (toggled, in, &key, 0, 3200);
    const auto keep = [&] (std::size_t from, std::size_t to)
    {
        const auto part = run (toggled, in, &key, from, to);
        std::copy (part.tap[0].begin() + static_cast<long> (from), part.tap[0].begin() + static_cast<long> (to),
                   got.tap[0].begin() + static_cast<long> (from));
        return part.main[0] != in[0];
    };
    toggled.setBandParams (0, keyed (300.0, 4.0, true));
    REQUIRE (keep (3200, 6400));  // the band did start working
    toggled.setBandParams (0, keyed (300.0, 4.0, false));
    keep (6400, kN);
    REQUIRE (got.tap[0] == expected.tap[0]);
}

TEST_CASE ("dyn engine tap: a band nobody listens to still starts from a clean detector")
{
    const auto in = noise (2, 12u);
    const auto key = noise (2, 13u);
    DynamicEqEngine used, fresh;
    used.prepare (kFs);
    fresh.prepare (kFs);
    used.setBandParams (0, keyed (300.0, 4.0, true));
    run (used, in, &key);
    used.setBandParams (0, keyed (300.0, 4.0, false));
    used.setBandParams (0, keyed (300.0, 4.0, true));
    fresh.setBandParams (0, keyed (300.0, 4.0, true));
    REQUIRE (run (used, in, &key).main == run (fresh, in, &key).main);
}

TEST_CASE ("dyn engine tap: changing the key while listening does not jump to silence")
{
    // Main and key are the same tone, so a click could only come from clearing the filter.
    std::vector<float> tone (kN);
    for (std::size_t i = 0; i < kN; ++i)
        tone[i] = 0.5f * static_cast<float> (std::cos (2.0 * std::numbers::pi * 300.0 * static_cast<double> (i) / kFs));
    const Chans audio (2, tone);
    for (const bool enabled : { false, true })
    {
        CAPTURE (enabled);
        DynamicEqEngine e;
        e.prepare (kFs);
        e.setBandParams (0, keyed (300.0, 4.0, enabled, false));
        e.setTapBand (0);
        auto out = run (e, audio, &audio, 0, 6400).tap[0];
        e.setBandParams (0, keyed (300.0, 4.0, enabled, true));
        const auto after = run (e, audio, &audio, 6400, kN).tap[0];
        std::copy (after.begin() + 6400, after.end(), out.begin() + 6400);
        REQUIRE (out == bandPassed (tone, 300.0, 4.0));
    }
}
