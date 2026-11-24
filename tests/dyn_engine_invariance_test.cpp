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

namespace {

std::vector<double> gatedTone (double f, double amp, double fs, std::size_t onSamples, std::size_t n)
{
    std::vector<double> x (n, 0.0);
    for (std::size_t i = 0; i < onSamples; ++i)
        x[i] = amp * std::sin (2.0 * kPi * f * static_cast<double> (i) / fs);
    return x;
}

double meanOf (const std::vector<float>& v, std::size_t from, std::size_t to)
{
    double s = 0.0;
    for (std::size_t i = from; i < to; ++i)
        s += static_cast<double> (v[i]);
    return s / static_cast<double> (to - from);
}

std::vector<float> runMono (double fs, const BandParams& p, const std::vector<double>& main, const std::vector<double>* key)
{
    DynamicEqEngine e;
    e.prepare (fs);
    e.setBandParams (0, p);
    const std::size_t n = main.size();
    std::vector<float> m (n), k, gr (n), g1 (n), g2 (n), g3 (n);
    for (std::size_t i = 0; i < n; ++i)
        m[i] = static_cast<float> (main[i]);
    if (key != nullptr)
    {
        k.resize (n);
        for (std::size_t i = 0; i < n; ++i)
            k[i] = static_cast<float> ((*key)[i]);
    }
    for (std::size_t s = 0; s < n; s += 512)
    {
        const int len = static_cast<int> (std::min<std::size_t> (512, n - s));
        float* mp[1] { m.data() + s };
        const float* kp[1] { key != nullptr ? k.data() + s : nullptr };
        float* gp[4] { gr.data() + s, g1.data() + s, g2.data() + s, g3.data() + s };
        e.process (mp, 1, key != nullptr ? kp : nullptr, key != nullptr ? 1 : 0, len, gp);
    }
    return gr;
}

} // namespace

TEST_CASE ("dyn engine rate: gain reduction and timing agree across sample rates", "[dyn]")
{
    const double rates[3] { 44100.0, 48000.0, 96000.0 };
    const double amp = std::pow (10.0, -10.0 / 20.0);
    double grWorst = 0.0, grMin = 1e9, grMax = -1e9;
    double atkMin = 1e9, atkMax = -1e9, relMin = 1e9, relMax = -1e9, atkErrWorst = 0.0, relErrWorst = 0.0;

    for (const double fs : rates)
    {
        // (a) steady reduction vs the oracle
        {
            const std::size_t n = static_cast<std::size_t> (fs);
            std::vector<double> x (n);
            for (std::size_t i = 0; i < n; ++i)
                x[i] = amp * std::sin (2.0 * kPi * 1000.0 * static_cast<double> (i) / fs);
            const auto gr = runMono (fs, mk (FilterType::Bell, 1000.0, 1.0, 0.0, -22.0, 4.0, 24.0, 20.0, 20.0, false), x, nullptr);
            const double mean = meanOf (gr, n - static_cast<std::size_t> (0.1 * fs), n);
            const double want = sdeq::test::expectedGrDb (fs, 1000.0, amp, 1000.0, 1.0, -22.0, 4.0, 24.0);
            grWorst = std::max (grWorst, std::abs (mean - want));
            grMin = std::min (grMin, mean - want);
            grMax = std::max (grMax, mean - want);
        }
        // (b) attack and release times, external key
        {
            const std::size_t on = static_cast<std::size_t> (2.5 * fs), n = 2 * on;
            const std::vector<double> key = gatedTone (4000.0, amp, fs, on, n);
            const std::vector<double> mainSig (n, 0.0);
            const auto grF = runMono (fs, mk (FilterType::Bell, 4000.0, 1.0, 0.0, -22.0, 4.0, 24.0, 20.0, 100.0, true), mainSig, &key);
            std::vector<double> gr (grF.begin(), grF.end());
            const double tail = 0.1 * fs;
            double rss = 0.0;
            for (std::size_t i = on - static_cast<std::size_t> (tail); i < on; ++i)
                rss += gr[i];
            rss /= tail;
            const double atk = (sdeq::test::crossingTime (gr, 0, (1.0 - 0.36787944117144233) * rss, true) + 1.0) / fs * 1000.0;
            const double rel = (sdeq::test::crossingTime (gr, on, 0.36787944117144233 * gr[on - 1], false) + 1.0) / fs * 1000.0;
            atkMin = std::min (atkMin, atk); atkMax = std::max (atkMax, atk);
            relMin = std::min (relMin, rel); relMax = std::max (relMax, rel);
            atkErrWorst = std::max (atkErrWorst, std::abs (atk - 20.0) / 20.0);
            relErrWorst = std::max (relErrWorst, std::abs (rel - 100.0) / 100.0);
        }
    }
    const double atkSpread = atkMax - atkMin, relSpread = relMax - relMin;
    CAPTURE (grWorst, grMax - grMin, atkMin, atkMax, relMin, relMax, atkErrWorst, relErrWorst);
    sdeq::test::logCalibration ("engine rate steady GR error dB", grWorst, 0.1);
    sdeq::test::logCalibration ("engine rate steady GR spread dB", grMax - grMin, 0.1);
    sdeq::test::logCalibration ("engine rate attack error", atkErrWorst, 0.1);
    sdeq::test::logCalibration ("engine rate release error", relErrWorst, 0.1);
    sdeq::test::logCalibration ("engine rate attack spread ms", atkSpread, 0.05);
    sdeq::test::logCalibration ("engine rate release spread ms", relSpread, 0.05);
    REQUIRE (grWorst <= 0.1);
    REQUIRE (grMax - grMin <= 0.1);
    REQUIRE (atkErrWorst <= 0.1);
    REQUIRE (relErrWorst <= 0.1);
    REQUIRE (atkSpread <= 0.05);
    REQUIRE (relSpread <= 0.05);
}
