#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <vector>

#include "dsp/Band.h"
#include "dsp/DynamicEqEngine.h"
#include "dsp/Svf.h"
#include "dsp_test_utils.h"
#include "dyn_test_utils.h"

namespace {

using sdeq::dsp::BandParams;
using sdeq::dsp::DynamicEqEngine;
using sdeq::dsp::FilterType;
using sdeq::dsp::NoKeyPolicy;

using Chans = std::vector<std::vector<float>>;

constexpr double kFs = 48000.0;
constexpr double kPi = std::numbers::pi;

struct EngineRun
{
    Chans out;
    Chans gr; // 4 bands
};

std::vector<float> toFloat (const std::vector<double>& v, double scale = 1.0)
{
    std::vector<float> f (v.size());
    for (std::size_t i = 0; i < v.size(); ++i)
        f[i] = static_cast<float> (v[i] * scale);
    return f;
}

// Runs the engine over in (1 or 2 channels) in blocks. key == nullptr passes no key at all.
EngineRun runEngine (DynamicEqEngine& e, const Chans& in, const Chans* key, std::size_t block = 512,
                     const std::array<BandParams, 4>* reapply = nullptr)
{
    const std::size_t n = in[0].size();
    EngineRun r;
    r.out = in;
    r.gr.assign (DynamicEqEngine::kNumBands, std::vector<float> (n, -1.0f));

    for (std::size_t s = 0; s < n; s += block)
    {
        if (reapply != nullptr)
            for (int b = 0; b < 4; ++b)
                e.setBandParams (b, (*reapply)[static_cast<std::size_t> (b)]);
        const int len = static_cast<int> (std::min (block, n - s));
        std::array<float*, 2> m {};
        for (std::size_t c = 0; c < in.size(); ++c)
            m[c] = r.out[c].data() + s;
        std::array<const float*, 2> k {};
        if (key != nullptr)
            for (std::size_t c = 0; c < key->size(); ++c)
                k[c] = (*key)[c].data() + s;
        std::array<float*, 4> g {};
        for (std::size_t b = 0; b < 4; ++b)
            g[b] = r.gr[b].data() + s;

        e.process (m.data(), static_cast<int> (in.size()), key != nullptr ? k.data() : nullptr,
                   key != nullptr ? static_cast<int> (key->size()) : 0, len, g.data());
    }
    return r;
}

BandParams make (FilterType type, double f, double q, double gain, double thr, double ratio, double maxCut,
                 double attack, double release, bool ext, bool enabled = true)
{
    BandParams p;
    p.enabled = enabled;
    p.type = type;
    p.freqHz = f;
    p.q = q;
    p.gainDb = gain;
    p.thresholdDb = thr;
    p.ratio = ratio;
    p.maxCutDb = maxCut;
    p.attackMs = attack;
    p.releaseMs = release;
    p.externalKey = ext;
    return p;
}

BandParams aggressive (int b, bool enabled)
{
    static const FilterType types[4] { FilterType::Bell, FilterType::LowShelf, FilterType::HighShelf, FilterType::BandPass };
    return make (types[b], 500.0 * (b + 1), 1.5, 12.0, -60.0, 20.0, 24.0, 0.1, 100.0, (b % 2) == 1, enabled);
}

Chans noiseStereo (std::size_t n, std::uint32_t seed, double scale)
{
    return { toFloat (sdeq::test::whiteNoise (n, seed), scale), toFloat (sdeq::test::whiteNoise (n, seed + 1), scale) };
}

bool sameAll (const Chans& a, const Chans& b, std::size_t& firstBad)
{
    for (std::size_t c = 0; c < a.size(); ++c)
        for (std::size_t i = 0; i < a[c].size(); ++i)
            if (! (a[c][i] == b[c][i]))
            {
                firstBad = i;
                return false;
            }
    return true;
}

} // namespace

TEST_CASE ("dyn engine disabled: all bands disabled is bit-transparent", "[dyn]")
{
    constexpr std::size_t n = 1u << 15;
    const float prefix[] { 0.0f, -0.0f, 1e-38f, 1e-45f, -1e-45f, 1.0f, -1.0f };

    for (const int channels : { 1, 2 })
    {
        Chans in = noiseStereo (n, 31, 1.0);
        in.resize (static_cast<std::size_t> (channels));
        for (auto& ch : in)
            for (std::size_t i = 0; i < std::size (prefix); ++i)
                ch[i] = prefix[i];
        const Chans key = noiseStereo (n, 77, 1.0);

        DynamicEqEngine e;
        e.prepare (kFs);
        for (int b = 0; b < 4; ++b)
            e.setBandParams (b, aggressive (b, false));

        const EngineRun r = runEngine (e, in, &key);
        std::size_t bad = 0;
        CAPTURE (channels, bad);
        bool ok = sameAll (r.out, in, bad);
        for (const auto& g : r.gr)
            for (const float v : g)
                ok = ok && v == 0.0f;
        REQUIRE (ok);
    }
}

TEST_CASE ("dyn engine disabled: a disabled band contributes nothing in the chain", "[dyn]")
{
    constexpr std::size_t n = 1u << 15;
    Chans in = noiseStereo (n, 5, 0.1);
    const auto tone = sdeq::test::toneWithFade (1000.0, 0.3, kFs, n, 0);
    for (auto& ch : in)
        for (std::size_t i = 0; i < n; ++i)
            ch[i] += static_cast<float> (tone[i]);

    const std::array<BandParams, 4> base {
        make (FilterType::Bell, 200.0, 1.0, 6.0, -30.0, 4.0, 12.0, 5.0, 50.0, false),
        make (FilterType::LowShelf, 80.0, 0.707, 4.0, -30.0, 4.0, 12.0, 5.0, 50.0, false),
        make (FilterType::HighShelf, 8000.0, 0.707, 4.0, -30.0, 4.0, 12.0, 5.0, 50.0, false),
        make (FilterType::Bell, 3000.0, 1.0, 6.0, -30.0, 4.0, 12.0, 5.0, 50.0, false)
    };

    int same = 0;
    for (int b = 0; b < 4; ++b)
    {
        DynamicEqEngine a, c;
        a.prepare (kFs);
        c.prepare (kFs);
        for (int i = 0; i < 4; ++i)
        {
            a.setBandParams (i, i == b ? aggressive (i, false) : base[static_cast<std::size_t> (i)]);
            c.setBandParams (i, i == b ? BandParams {} : base[static_cast<std::size_t> (i)]);
        }
        const EngineRun ra = runEngine (a, in, nullptr);
        const EngineRun rc = runEngine (c, in, nullptr);
        std::size_t bad = 0;
        CAPTURE (b);
        if (sameAll (ra.out, rc.out, bad) && sameAll (ra.gr, rc.gr, bad))
            ++same;
    }
    REQUIRE (same == 4);
}

TEST_CASE ("dyn engine rest: max cut 0 equals a static filter cascade", "[dyn]")
{
    constexpr std::size_t n = 1u << 15;
    const Chans in = noiseStereo (n, 9, 0.3);
    const Chans key = noiseStereo (n, 19, 1.0);

    const std::array<BandParams, 4> ps {
        make (FilterType::Bell, 200.0, 1.0, 6.0, -60.0, 4.0, 0.0, 5.0, 50.0, true),
        make (FilterType::LowShelf, 80.0, 0.707, -4.0, -60.0, 4.0, 0.0, 5.0, 50.0, true),
        make (FilterType::HighShelf, 8000.0, 0.707, 3.0, -60.0, 4.0, 0.0, 5.0, 50.0, true),
        make (FilterType::Bell, 3000.0, 2.0, -6.0, -60.0, 4.0, 0.0, 5.0, 50.0, true)
    };

    DynamicEqEngine e;
    e.prepare (kFs);
    std::array<sdeq::dsp::SvfDesign, 4> d;
    for (std::size_t b = 0; b < 4; ++b)
    {
        e.setBandParams (static_cast<int> (b), ps[b]);
        d[b].setup (ps[b].type, kFs, ps[b].freqHz, ps[b].q, ps[b].gainDb);
    }
    const EngineRun r = runEngine (e, in, &key);

    Chans ref = in;
    std::array<std::array<sdeq::dsp::SvfState, 2>, 4> st {};
    for (std::size_t c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < n; ++i)
        {
            double x = static_cast<double> (in[c][i]);
            for (std::size_t b = 0; b < 4; ++b)
                x = sdeq::dsp::tick (d[b].coeffs(), st[b][c], x);
            ref[c][i] = static_cast<float> (x);
        }

    std::size_t bad = 0;
    CAPTURE (bad);
    REQUIRE (sameAll (r.out, ref, bad));
}

TEST_CASE ("dyn engine robust: empty and invalid calls are no-ops", "[dyn]")
{
    constexpr std::size_t n = 4096;
    const Chans warm = noiseStereo (1024, 3, 0.2);
    const Chans block = noiseStereo (n, 4, 0.2);
    const BandParams p = make (FilterType::Bell, 1000.0, 1.0, 3.0, -40.0, 4.0, 12.0, 5.0, 50.0, false);

    DynamicEqEngine a, b;
    for (DynamicEqEngine* e : { &a, &b })
    {
        e->prepare (kFs);
        e->setBandParams (0, p);
        runEngine (*e, warm, nullptr);
    }

    int clean = 0;
    for (int variant = 0; variant < 5; ++variant)
    {
        Chans buf = noiseStereo (64, 8, 0.5);
        const Chans orig = buf;
        float* two[2] { buf[0].data(), buf[1].data() };
        float* nullSecond[2] { buf[0].data(), nullptr };
        const float* k[2] { buf[0].data(), buf[1].data() };
        switch (variant)
        {
            case 0: a.process (two, 2, k, 2, 0); break;
            case 1: a.process (two, 2, k, 2, -5); break;
            case 2: a.process (nullptr, 2, k, 2, 64); break;
            case 3: a.process (two, 0, k, 2, 64); break;
            default: a.process (nullSecond, 2, k, 2, 64); break;
        }
        std::size_t bad = 0;
        const bool untouched = sameAll (buf, orig, bad);
        const EngineRun ra = runEngine (a, block, nullptr);
        const EngineRun rb = runEngine (b, block, nullptr);
        if (untouched && sameAll (ra.out, rb.out, bad) && sameAll (ra.gr, rb.gr, bad))
            ++clean;
    }
    REQUIRE (clean == 5);
}

TEST_CASE ("dyn engine rest: all bands at rest null against the input", "[dyn]")
{
    constexpr std::size_t n = 1u << 16;
    const std::array<BandParams, 4> ps {
        make (FilterType::Bell, 100.0, 1.0, 0.0, 0.0, 4.0, 24.0, 10.0, 100.0, false),
        make (FilterType::LowShelf, 80.0, 0.707, 0.0, 0.0, 4.0, 24.0, 10.0, 100.0, false),
        make (FilterType::HighShelf, 8000.0, 0.707, 0.0, 0.0, 4.0, 24.0, 10.0, 100.0, false),
        make (FilterType::Bell, 3000.0, 1.0, 0.0, 0.0, 4.0, 24.0, 10.0, 100.0, false)
    };

    bool ok = true;
    for (const int channels : { 1, 2 })
    {
        Chans in = noiseStereo (n, 41, 0.01);
        in.resize (static_cast<std::size_t> (channels));
        DynamicEqEngine e;
        e.prepare (kFs);
        for (int b = 0; b < 4; ++b)
            e.setBandParams (b, ps[static_cast<std::size_t> (b)]);
        const EngineRun r = runEngine (e, in, nullptr);
        std::size_t bad = 0;
        ok = ok && sameAll (r.out, in, bad);
        for (const auto& g : r.gr)
            for (const float v : g)
                ok = ok && v == 0.0f;
    }
    REQUIRE (ok);
}

TEST_CASE ("dyn engine rest: output nulls exactly once reduction has released", "[dyn]")
{
    constexpr std::size_t n = 3 * 48000;
    constexpr std::size_t burstEnd = 24000;
    constexpr double releaseMs = 50.0;
    const double freqs[4] { 100.0, 1000.0, 3000.0, 8000.0 };

    Chans in { toFloat (sdeq::test::whiteNoise (n, 43), 0.01) };
    std::vector<float> k (n, 0.0f);
    for (std::size_t i = 0; i < burstEnd; ++i)
        for (const double f : freqs)
            k[i] += static_cast<float> (std::pow (10.0, -12.0 / 20.0) * std::sin (2.0 * kPi * f * static_cast<double> (i) / kFs));
    const Chans key { k, k };

    DynamicEqEngine e;
    e.prepare (kFs);
    for (int b = 0; b < 4; ++b)
        e.setBandParams (b, make (FilterType::Bell, freqs[b], 1.0, 0.0, -30.0, 4.0, 12.0, 10.0, releaseMs, true));
    const EngineRun r = runEngine (e, in, &key);

    std::size_t lastNonZero = 0;
    float maxGr = 0.0f;
    for (const auto& g : r.gr)
        for (std::size_t i = 0; i < n; ++i)
        {
            maxGr = std::max (maxGr, g[i]);
            if (g[i] != 0.0f)
                lastNonZero = std::max (lastNonZero, i + 1);
        }
    const std::size_t n0 = lastNonZero;
    const double constants = (static_cast<double> (n0) - static_cast<double> (burstEnd)) / (releaseMs * 1e-3 * kFs);
    sdeq::test::logCalibration ("engine release-to-null time constants (tol 20)", constants, 20.0);
    std::printf ("CALIBRATION engine n0=%zu burstEnd=%zu maxGr=%.3f\n", n0, burstEnd, static_cast<double> (maxGr));

    bool exact = true;
    std::size_t firstBad = 0;
    for (std::size_t i = n0; i < n; ++i)
        if (! (r.out[0][i] == in[0][i]))
        {
            exact = false;
            firstBad = i;
            break;
        }
    CAPTURE (n0, firstBad, constants);
    REQUIRE (n0 < n);
    REQUIRE (constants <= 20.0);
    REQUIRE (maxGr > 3.0f);
    REQUIRE (exact);
}

TEST_CASE ("dyn engine disabled: a re-enabled band starts clean", "[dyn]")
{
    constexpr std::size_t n = 24000;
    const BandParams p = make (FilterType::Bell, 1000.0, 1.0, 0.0, -30.0, 4.0, 12.0, 10.0, 100.0, false);
    auto mk = [&] (std::uint32_t seed) {
        Chans c = noiseStereo (n, seed, 0.1);
        const auto t = sdeq::test::toneWithFade (1000.0, 0.3, kFs, n, 0);
        for (auto& ch : c)
            for (std::size_t i = 0; i < n; ++i)
                ch[i] += static_cast<float> (t[i]);
        return c;
    };
    const Chans seg1 = mk (51), seg2 = mk (53);

    DynamicEqEngine a, b;
    a.prepare (kFs);
    b.prepare (kFs);
    a.setBandParams (0, p);
    b.setBandParams (0, p);

    runEngine (a, seg1, nullptr);
    BandParams off = p;
    off.enabled = false;
    a.setBandParams (0, off);
    runEngine (a, noiseStereo (64, 55, 0.1), nullptr);
    a.setBandParams (0, p);

    const EngineRun ra = runEngine (a, seg2, nullptr);
    const EngineRun rb = runEngine (b, seg2, nullptr);
    float maxGr = 0.0f;
    for (const float v : rb.gr[0])
        maxGr = std::max (maxGr, v);
    std::size_t bad = 0;
    CAPTURE (bad);
    REQUIRE (maxGr > 1.0f);
    REQUIRE ((sameAll (ra.out, rb.out, bad) && sameAll (ra.gr, rb.gr, bad)));
}

TEST_CASE ("dyn engine block: re-applied unchanged params are a no-op", "[dyn]")
{
    constexpr std::size_t n = 1u << 15;
    Chans in = noiseStereo (n, 61, 0.2);
    const auto t = sdeq::test::toneWithFade (1000.0, 0.4, kFs, n, 0);
    for (auto& ch : in)
        for (std::size_t i = 0; i < n; ++i)
            ch[i] += static_cast<float> (t[i]);

    const std::array<BandParams, 4> ps {
        make (FilterType::Bell, 1000.0, 1.0, 3.0, -30.0, 4.0, 12.0, 5.0, 50.0, false),
        make (FilterType::LowShelf, 80.0, 0.707, 2.0, -30.0, 4.0, 12.0, 5.0, 50.0, false),
        make (FilterType::HighShelf, 8000.0, 0.707, -2.0, -30.0, 4.0, 12.0, 5.0, 50.0, false),
        make (FilterType::Bell, 3000.0, 2.0, 4.0, -30.0, 4.0, 12.0, 5.0, 50.0, false)
    };

    DynamicEqEngine a, b;
    a.prepare (kFs);
    b.prepare (kFs);
    for (int i = 0; i < 4; ++i)
        b.setBandParams (i, ps[static_cast<std::size_t> (i)]);
    const EngineRun ra = runEngine (a, in, nullptr, 64, &ps);
    const EngineRun rb = runEngine (b, in, nullptr, 64);

    float maxGr = 0.0f;
    for (const auto& g : rb.gr)
        for (const float v : g)
            maxGr = std::max (maxGr, v);
    std::size_t bad = 0;
    CAPTURE (bad);
    REQUIRE (maxGr > 3.0f);
    REQUIRE ((sameAll (ra.out, rb.out, bad) && sameAll (ra.gr, rb.gr, bad)));
}
