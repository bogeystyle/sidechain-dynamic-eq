#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

#include "dsp/Band.h"
#include "dsp/DynamicEqEngine.h"
#include "dsp_test_utils.h"

namespace {

using sdeq::dsp::BandParams;
using sdeq::dsp::DynamicEqEngine;
using sdeq::dsp::FilterType;

BandParams mkBand (FilterType type, double f, double gain, bool ext)
{
    BandParams p;
    p.enabled = true;
    p.type = type;
    p.freqHz = f;
    p.q = 1.0;
    p.gainDb = gain;
    p.thresholdDb = -40.0;
    p.ratio = 6.0;
    p.maxCutDb = 18.0;
    p.attackMs = 2.0;
    p.releaseMs = 40.0;
    p.externalKey = ext;
    return p;
}

void setupBands (DynamicEqEngine& e)
{
    e.setBandParams (0, mkBand (FilterType::Bell, 200.0, 3.0, false));
    e.setBandParams (1, mkBand (FilterType::Bell, 1000.0, 0.0, true));
    e.setBandParams (2, mkBand (FilterType::LowShelf, 100.0, -2.0, false));
    e.setBandParams (3, mkBand (FilterType::HighShelf, 6000.0, 2.0, true));
}

std::vector<float> noise (std::size_t n, std::uint32_t seed, double scale)
{
    const auto d = sdeq::test::whiteNoise (n, seed);
    std::vector<float> f (n);
    for (std::size_t i = 0; i < n; ++i)
        f[i] = static_cast<float> (d[i] * scale);
    return f;
}

bool allFinite (const std::vector<float>& v)
{
    for (const float x : v)
        if (! std::isfinite (x))
            return false;
    return true;
}

void burst (std::vector<float>& v, std::size_t at)
{
    const float bad[3] { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                         -std::numeric_limits<float>::infinity() };
    for (std::size_t k = 0; k < 3; ++k)
        for (std::size_t i = 0; i < 100; ++i)
            v[at + k * 400 + i] = bad[k];
}

} // namespace

TEST_CASE ("dyn engine robust: non-finite main and key stay finite", "[dyn]")
{
    constexpr double fs = 48000.0;
    constexpr std::size_t n = 48000;
    DynamicEqEngine e;
    e.prepare (fs);
    setupBands (e);

    std::array<std::vector<float>, 2> m { noise (n, 1, 0.3), noise (n, 2, 0.3) };
    std::array<std::vector<float>, 2> k { noise (n, 3, 0.3), noise (n, 4, 0.3) };
    for (auto& ch : m)
        burst (ch, static_cast<std::size_t> (0.2 * fs));
    for (auto& ch : k)
        burst (ch, static_cast<std::size_t> (0.4 * fs));

    bool finite = true;
    for (std::size_t s = 0; s < n; s += 4096)
    {
        const int len = static_cast<int> (std::min<std::size_t> (4096, n - s));
        float* mp[2] { m[0].data() + s, m[1].data() + s };
        const float* kp[2] { k[0].data() + s, k[1].data() + s };
        e.process (mp, 2, kp, 2, len);
    }
    finite = allFinite (m[0]) && allFinite (m[1]);

    // Disabled-band pass-through of non-finite host samples is intended (bit-transparency), not asserted.
    constexpr std::size_t tailLen = 1u << 20;
    std::vector<float> zeros (4096, 0.0f), zk (4096, 0.0f);
    std::vector<float> zl (4096), zr (4096);
    for (std::size_t s = 0; s < tailLen; s += 4096)
    {
        zl = zeros;
        zr = zeros;
        float* mp[2] { zl.data(), zr.data() };
        const float* kp[2] { zk.data(), zk.data() };
        e.process (mp, 2, kp, 2, 4096);
        finite = finite && allFinite (zl) && allFinite (zr);
    }
    bool exactZero = true;
    for (int b = 0; b < 4; ++b)
        exactZero = exactZero && e.band (b).reductionDb() == 0.0 && e.band (b).levelDb() == -120.0;
    for (std::size_t i = 4096 - 1000; i < 4096; ++i)
        exactZero = exactZero && zl[i] == 0.0f && zr[i] == 0.0f;
    CAPTURE (finite, exactZero, e.band (0).reductionDb(), e.band (0).levelDb(), zl[4095]);
    REQUIRE (finite);
    REQUIRE (exactZero);
}

TEST_CASE ("dyn engine robust: channel mismatches stay in bounds", "[dyn]")
{
    constexpr double fs = 48000.0;
    constexpr int n = 4096;
    const auto l = noise (n, 11, 0.3), r = noise (n, 12, 0.3), c3 = noise (n, 13, 0.3);
    const auto kl = noise (n, 14, 0.3), kr = noise (n, 15, 0.3), k3 = noise (n, 16, 0.3);

    struct Out { std::vector<float> a, b, c; };
    auto run = [&] (int numMain, int numKey, bool keyNull) {
        DynamicEqEngine e;
        e.prepare (fs);
        setupBands (e);
        Out o { l, r, c3 };
        float* mp[3] { o.a.data(), o.b.data(), o.c.data() };
        const float* kp[3] { kl.data(), kr.data(), k3.data() };
        e.process (mp, numMain, keyNull ? nullptr : kp, numKey, n);
        return o;
    };

    int passed = 0;
    const Out ref = run (2, 2, false);
    { // (1) mono main + stereo key
        const Out o = run (1, 2, false);
        passed += allFinite (o.a) ? 1 : 0;
    }
    { // (2) stereo main + mono key
        const Out o = run (2, 1, false);
        passed += (allFinite (o.a) && allFinite (o.b)) ? 1 : 0;
    }
    { // (3) numMain 3: third channel untouched, first two equal the numMain 2 run
        const Out o = run (3, 2, false);
        passed += (o.c == c3 && o.a == ref.a && o.b == ref.b) ? 1 : 0;
    }
    { // (4) numKey 3 equals numKey 2
        const Out o = run (2, 3, false);
        passed += (o.a == ref.a && o.b == ref.b) ? 1 : 0;
    }
    { // (5) numKey 0 with a non-null array follows internal keying (same as no key at all)
        const Out o = run (2, 0, false);
        const Out internal = run (2, 0, true);
        passed += (allFinite (o.a) && allFinite (o.b) && o.a == internal.a && o.b == internal.b) ? 1 : 0;
    }
    CAPTURE (passed);
    REQUIRE (passed == 5);
}
