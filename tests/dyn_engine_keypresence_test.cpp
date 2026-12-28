// IN-03 / D4: the key flips present -> absent -> present at block edges. Output must be finite,
// identical for every block size, and no worse than a continuous key whose level steps at the
// same instants. Flips happen at tone peaks (3 kHz cosine at samples 24000 and 48000).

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
using sdeq::dsp::NoKeyPolicy;

constexpr double kFs = 48000.0;
constexpr double kPi = std::numbers::pi;
constexpr int kFlip1 = 24000; // 0.5 s
constexpr int kFlip2 = 48000; // 1.0 s
constexpr int kTotal = 72000; // 1.5 s
using Chans = std::vector<std::vector<float>>;

Chans cosTone (int n, double amp, double hz = 3000.0)
{
    Chans c (2, std::vector<float> (static_cast<std::size_t> (n)));
    for (int i = 0; i < n; ++i)
        for (auto& ch : c)
            ch[static_cast<std::size_t> (i)] = static_cast<float> (amp * std::cos (2.0 * kPi * hz * i / kFs));
    return c;
}

BandParams band3()
{
    BandParams p;
    p.enabled = true;
    p.type = FilterType::Bell;
    p.freqHz = 3000.0;
    p.q = 1.0;
    p.thresholdDb = -35.0;
    p.ratio = 4.0;
    p.maxCutDb = 9.0;
    p.attackMs = 5.0;
    p.releaseMs = 120.0;
    p.externalKey = true;
    return p;
}

// presentFlags: true when the key pointer is supplied for that segment.
Chans runFlips (int blockSize, NoKeyPolicy policy, const Chans& key, bool flips)
{
    DynamicEqEngine e;
    e.prepare (kFs);
    e.setNoKeyPolicy (policy);
    e.setBandParams (3, band3());
    Chans out = cosTone (kTotal, 0.5);
    const std::array<int, 4> cuts { 0, kFlip1, kFlip2, kTotal };
    for (std::size_t s = 0; s < 3; ++s)
    {
        const bool present = ! flips || s != 1;
        for (int pos = cuts[s]; pos < cuts[s + 1]; pos += blockSize)
        {
            const int n = std::min (blockSize, cuts[s + 1] - pos);
            std::array<float*, 2> m { out[0].data() + pos, out[1].data() + pos };
            std::array<const float*, 2> k { key[0].data() + pos, key[1].data() + pos };
            e.process (m.data(), 2, present ? k.data() : nullptr, present ? 2 : 0, n);
        }
    }
    return out;
}

// Well below the -35 dB threshold, so a flip takes the band from 0 dB to max cut and back. (At 0.1
// the key alone already reaches max cut and a flip changes nothing.)
constexpr double kQuietKey = 0.003;

float maxStep (const std::vector<float>& x, int from, int to)
{
    float m = 0.0f;
    for (int i = std::max (from, 1); i < to; ++i)
        m = std::max (m, std::abs (x[static_cast<std::size_t> (i)] - x[static_cast<std::size_t> (i - 1)]));
    return m;
}

// Key of kQuietKey for [0, flip1), 0.5 for [flip1, flip2), kQuietKey after: what the band hears when the
// key flips to the main (0.5) and back.
Chans steppedKey()
{
    Chans k = cosTone (kTotal, kQuietKey);
    for (auto& ch : k)
        for (int i = kFlip1; i < kFlip2; ++i)
            ch[static_cast<std::size_t> (i)] = static_cast<float> (0.5 * std::cos (2.0 * kPi * 3000.0 * i / kFs));
    return k;
}

void requireFiniteAndBlockInvariant (NoKeyPolicy policy)
{
    const Chans key = cosTone (kTotal, kQuietKey);
    const Chans ref = runFlips (480, policy, key, true);
    for (const auto& ch : ref)
        for (const float v : ch)
            REQUIRE (std::isfinite (v));
    for (const int bs : { 7, 64 })
    {
        const Chans got = runFlips (bs, policy, key, true);
        for (std::size_t c = 0; c < 2; ++c)
            REQUIRE (std::memcmp (got[c].data(), ref[c].data(), ref[c].size() * sizeof (float)) == 0);
    }
}

} // namespace

TEST_CASE ("dyn_engine_keypresence: UseInternal flips are finite and identical for block sizes 7, 64, 480")
{
    requireFiniteAndBlockInvariant (NoKeyPolicy::UseInternal);
}

TEST_CASE ("dyn_engine_keypresence: NoReduction flips are finite and identical for block sizes 7, 64, 480")
{
    requireFiniteAndBlockInvariant (NoKeyPolicy::NoReduction);
}

TEST_CASE ("dyn_engine_keypresence: a presence flip is no worse than a key level step (D4)")
{
    const Chans flip = runFlips (480, NoKeyPolicy::UseInternal, cosTone (kTotal, kQuietKey), true);
    const Chans cont = runFlips (480, NoKeyPolicy::UseInternal, steppedKey(), false);
    // The flips must really change the cut, or the bound below proves nothing.
    REQUIRE (maxStep (flip[0], kFlip1 - 480, kFlip1) > 2.0f * maxStep (flip[0], kFlip2 - 480, kFlip2));
    const float tone = maxStep (cosTone (kTotal, 0.5)[0], 0, kTotal);
    for (const int at : { kFlip1, kFlip2 })
    {
        const float flipStep = maxStep (flip[0], at, at + 480);
        const float bound = maxStep (cont[0], at, at + 480);
        std::printf ("keypresence flip@%d: flip=%.6f bound=%.6f (continuous=%.6f tone=%.6f)\n", at, flipStep,
                     bound, maxStep (cont[0], at, at + 480), tone);
        REQUIRE (flipStep <= bound);
    }
}

TEST_CASE ("dyn_engine_keypresence: an Internal band ignores a present key")
{
    // Quiet key: a band that listened to it would not cut at all.
    const Chans key = cosTone (kTotal, kQuietKey);
    const auto run = [&key] (bool present)
    {
        DynamicEqEngine e;
        e.prepare (kFs);
        auto p = band3();
        p.externalKey = false;
        e.setBandParams (3, p);
        Chans out = cosTone (kTotal, 0.5);
        std::array<float*, 2> m { out[0].data(), out[1].data() };
        std::array<const float*, 2> k { key[0].data(), key[1].data() };
        e.process (m.data(), 2, present ? k.data() : nullptr, present ? 2 : 0, kTotal);
        return out;
    };
    const Chans with = run (true), without = run (false);
    for (std::size_t c = 0; c < 2; ++c)
        REQUIRE (std::memcmp (with[c].data(), without[c].data(), with[c].size() * sizeof (float)) == 0);
    REQUIRE (maxStep (without[0], kTotal - 480, kTotal) < 0.5f * maxStep (cosTone (kTotal, 0.5)[0], 0, kTotal));
}
