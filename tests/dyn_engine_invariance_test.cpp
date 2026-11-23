#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <numeric>
#include <vector>

#include "dsp/DynamicEqEngine.h"
#include "dsp_test_utils.h"
#include "dyn_test_utils.h"

namespace {

using sdeq::dsp::BandParams;
using sdeq::dsp::DynamicEqEngine;
using sdeq::dsp::FilterType;

constexpr double kPi = std::numbers::pi;
using Chans = std::vector<std::vector<float>>;

struct Run
{
    Chans out;
    Chans gr;
};

BandParams mk (FilterType type, double f, double q, double gain, double thr, double ratio, double maxCut,
               double attack, double release, bool ext, double detHz = 0.0)
{
    BandParams p;
    p.enabled = true;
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
    if (detHz > 0.0)
    {
        p.detectorFollowsBand = false;
        p.detectorFreqHz = detHz;
    }
    return p;
}

// Walks a partition, calling process once per block (zero-length blocks included) with offset
// pointers. reapply re-sends all band params before every block.
Run runPartition (double fs, const std::array<BandParams, 4>& params, const Chans& in, const Chans& key,
                  const std::vector<int>& parts, bool reapply = true, bool nudgeOddBlocks = false)
{
    DynamicEqEngine e;
    e.prepare (fs);
    for (int b = 0; b < 4; ++b)
        e.setBandParams (b, params[static_cast<std::size_t> (b)]);

    Run r;
    r.out = in;
    r.gr.assign (4, std::vector<float> (in[0].size(), -1.0f));
    std::size_t off = 0;
    std::size_t blockIndex = 0;
    for (const int len : parts)
    {
        if (reapply)
            for (int b = 0; b < 4; ++b)
            {
                BandParams p = params[static_cast<std::size_t> (b)];
                if (nudgeOddBlocks && (blockIndex & 1u) != 0u)
                    p.attackMs += 1e-9;
                e.setBandParams (b, p);
            }
        std::array<float*, 2> m { r.out[0].data() + off, r.out[1].data() + off };
        std::array<const float*, 2> k { key[0].data() + off, key[1].data() + off };
        std::array<float*, 4> g {};
        for (std::size_t b = 0; b < 4; ++b)
            g[b] = r.gr[b].data() + off;
        e.process (m.data(), 2, k.data(), 2, len, g.data());
        off += static_cast<std::size_t> (len);
        ++blockIndex;
    }
    return r;
}

} // namespace

TEST_CASE ("dyn oracle: partitions cover the signal exactly", "[dyn]")
{
    constexpr std::size_t total = 32768;
    bool ok = true;
    for (const int b : { 1, 7, 64, 513, 4096 })
    {
        const std::vector<int> p = sdeq::test::fixedPartition (total, b);
        ok = ok && std::accumulate (p.begin(), p.end(), std::size_t { 0 }) == total
             && *std::max_element (p.begin(), p.end()) <= b;
    }
    const std::vector<int> r1 = sdeq::test::randomPartition (total, 99, 700);
    const std::vector<int> r2 = sdeq::test::randomPartition (total, 99, 700);
    const auto zeros = std::count (r1.begin(), r1.end(), 0);
    CAPTURE (zeros, r1.size());
    ok = ok && std::accumulate (r1.begin(), r1.end(), std::size_t { 0 }) == total && zeros >= 3 && r1 == r2
         && *std::max_element (r1.begin(), r1.end()) <= 700;
    REQUIRE (ok);
}

TEST_CASE ("dyn engine block: output is identical for every block size", "[dyn]")
{
    constexpr std::size_t n = 1u << 15;
    const std::array<BandParams, 4> params {
        mk (FilterType::Bell, 100.0, 1.0, 3.0, -30.0, 4.0, 12.0, 5.0, 50.0, false),
        mk (FilterType::Bell, 1000.0, 2.0, 0.0, -30.0, 4.0, 12.0, 5.0, 50.0, true, 2000.0),
        mk (FilterType::LowShelf, 80.0, 0.707, -2.0, -30.0, 4.0, 12.0, 5.0, 50.0, false),
        mk (FilterType::HighShelf, 6000.0, 1.0, 0.0, -30.0, 4.0, 12.0, 5.0, 50.0, true)
    };

    double worstGr = 0.0;
    std::size_t comparisons = 0;
    std::size_t mismatches = 0;
    std::string firstBad;
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Chans in (2, std::vector<float> (n)), key (2, std::vector<float> (n));
        const auto noiseL = sdeq::test::whiteNoise (n, 5);
        const auto noiseR = sdeq::test::whiteNoise (n, 6);
        const double mainHz[3] { 100.0, 2000.0, 6000.0 };
        for (std::size_t i = 0; i < n; ++i)
        {
            const double t = static_cast<double> (i) / fs;
            const double f = mainHz[(i / 4096) % 3];
            const double tone = 0.3 * std::sin (2.0 * kPi * f * t);
            in[0][i] = static_cast<float> (0.2 * noiseL[i] + tone);
            in[1][i] = static_cast<float> (0.2 * noiseR[i] + tone);
            const bool on = ((i / 3000) % 2) == 0;
            const double k1 = on ? 0.3 * std::sin (2.0 * kPi * 1000.0 * t) : 0.0;
            const double k2 = on ? 0.3 * std::sin (2.0 * kPi * 6000.0 * t) : 0.0;
            key[0][i] = static_cast<float> (k1 + k2);
            key[1][i] = static_cast<float> (k2 + k1);
        }

        const Run ref = runPartition (fs, params, in, key, { static_cast<int> (n) });
        for (const auto& g : ref.gr)
            for (const float v : g)
                worstGr = std::max (worstGr, static_cast<double> (v));

        std::vector<std::pair<std::string, std::vector<int>>> parts;
        for (const int b : { 1, 7, 64, 513, 4096 })
            parts.emplace_back ("fixed" + std::to_string (b), sdeq::test::fixedPartition (n, b));
        parts.emplace_back ("random", sdeq::test::randomPartition (n, 99, 700));

        for (const auto& [name, part] : parts)
        {
            const Run r = runPartition (fs, params, in, key, part);
            ++comparisons;
            bool same = true;
            for (std::size_t c = 0; c < 2 && same; ++c)
                for (std::size_t i = 0; i < n; ++i)
                    if (! (r.out[c][i] == ref.out[c][i]))
                    {
                        same = false;
                        break;
                    }
            for (std::size_t b = 0; b < 4 && same; ++b)
                for (std::size_t i = 0; i < n; ++i)
                    if (! (r.gr[b][i] == ref.gr[b][i]))
                    {
                        same = false;
                        break;
                    }
            if (! same)
            {
                ++mismatches;
                if (firstBad.empty())
                    firstBad = name + "@" + std::to_string (static_cast<int> (fs));
            }
        }
    }
    CAPTURE (comparisons, mismatches, firstBad, worstGr);
    REQUIRE (comparisons == 18);
    REQUIRE (mismatches == 0);
    REQUIRE (worstGr > 3.0);
    std::printf ("CALIBRATION engine block maxGr=%.3f dB comparisons=%zu\n", worstGr, comparisons);
}
