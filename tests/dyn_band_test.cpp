#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <numbers>
#include <string>
#include <vector>

#include "dsp/Band.h"
#include "dsp/Svf.h"
#include "dyn_test_helpers.h"
#include "dyn_test_utils.h"

namespace {

// Feeds a mono sine key to the band one sample at a time and returns the reduction after
// every sample.
std::vector<double> runKeyTone (sdeq::dsp::Band& band, double fs, double toneHz, double amp, std::size_t numSamples)
{
    std::vector<double> key (numSamples);
    for (std::size_t n = 0; n < numSamples; ++n)
        key[n] = amp * std::sin (2.0 * std::numbers::pi * toneHz * static_cast<double> (n) / fs);
    return sdeq::test::runBand (band, key, nullptr).gr;
}

bool sameCoeffs (const sdeq::dsp::SvfCoeffs& a, const sdeq::dsp::SvfCoeffs& b)
{
    return a.g == b.g && a.k == b.k && a.a1 == b.a1 && a.a2 == b.a2 && a.a3 == b.a3
           && a.m0 == b.m0 && a.m1 == b.m1 && a.m2 == b.m2;
}

} // namespace

TEST_CASE ("dyn band tracer: in-band key tone gives the expected gain reduction")
{
    constexpr double fs = 48000.0;
    constexpr double toneHz = 1000.0;
    constexpr double tolDb = 0.05;
    const double amp = std::pow (10.0, -10.0 / 20.0);

    sdeq::dsp::BandParams p;
    p.enabled = true;
    p.type = sdeq::dsp::FilterType::Bell;
    p.freqHz = 1000.0;
    p.q = 1.0;
    p.gainDb = 0.0;
    p.thresholdDb = -22.0;
    p.ratio = 4.0;
    p.maxCutDb = 24.0;
    p.attackMs = 20.0;
    p.releaseMs = 20.0;
    p.externalKey = false;
    p.detectorFollowsBand = true;

    sdeq::dsp::Band band;
    band.prepare (fs);
    band.setParams (p);

    const std::vector<double> gr = runKeyTone (band, fs, toneHz, amp, 48000);
    REQUIRE (gr.size() == 48000);

    // Last 4800 samples are 100 whole key cycles, so the 2f ripple averages out.
    double sum = 0.0;
    for (std::size_t n = gr.size() - 4800; n < gr.size(); ++n)
        sum += gr[n];
    const double measured = sum / 4800.0;

    const double expected = sdeq::test::expectedGrDb (fs, toneHz, amp, p.freqHz, p.q, p.thresholdDb, p.ratio, p.maxCutDb);
    const double err = std::abs (measured - expected);
    sdeq::test::logCalibration ("dyn band tracer", err, tolDb);

    CAPTURE (measured, expected);
    CHECK (std::isfinite (err));
    CHECK (err <= tolDb);

    // The audio filter must be exactly what a fresh design gives for the same gain.
    sdeq::dsp::SvfDesign fresh;
    fresh.setup (sdeq::dsp::FilterType::Bell, fs, 1000.0, 1.0, 0.0 - band.reductionDb());
    CHECK (sameCoeffs (band.audioCoeffs(), fresh.coeffs()));
}

namespace {

using sdeq::dsp::Band;
using sdeq::dsp::BandParams;
using sdeq::dsp::FilterType;

BandParams bandParams (FilterType type, double fc, double q, double staticDb, double thr, double ratio, double maxCut)
{
    BandParams p;
    p.enabled = true;
    p.type = type;
    p.freqHz = fc;
    p.q = q;
    p.gainDb = staticDb;
    p.thresholdDb = thr;
    p.ratio = ratio;
    p.maxCutDb = maxCut;
    p.attackMs = 20.0;
    p.releaseMs = 20.0;
    p.externalKey = false;
    p.detectorFollowsBand = true;
    return p;
}

// Runs a mono key vector through the band and returns reductionDb() after every sample.
std::vector<double> runKey (Band& band, const std::vector<double>& key)
{
    std::vector<double> gr;
    gr.reserve (key.size());
    for (const double k : key)
    {
        band.updateGain (&k, 1);
        gr.push_back (band.reductionDb());
    }
    return gr;
}

double meanOfLast (const std::vector<double>& v, std::size_t count)
{
    double sum = 0.0;
    for (std::size_t i = v.size() - count; i < v.size(); ++i)
        sum += v[i];
    return sum / static_cast<double> (count);
}

} // namespace

TEST_CASE ("dyn band static curve: steady reduction matches the oracle")
{
    constexpr double fs = 48000.0;
    constexpr double tolDb = 0.05;
    const double amp = std::pow (10.0, -10.0 / 20.0);
    const auto key = sdeq::test::toneWithFade (1000.0, amp, fs, 48000, 480);
    sdeq::test::WorstError worstFree;
    double worstShort = 0.0, worstSlack = 0.0;
    int runs = 0, freePoints = 0, adjacentPoints = 0;
    bool inRange = true, ratioOneZero = true, capBound = true;
    std::string where;

    for (double thr : { -40.0, -22.0, -16.0, -12.0, -8.0, 0.0 })
        for (double ratio : { 1.0, 2.0, 4.0, 20.0 })
            for (double maxCut : { 3.0, 6.0, 24.0 })
            {
                Band band;
                band.prepare (fs);
                band.setParams (bandParams (FilterType::Bell, 1000.0, 1.0, 0.0, thr, ratio, maxCut));
                const auto gr = runKey (band, key);
                for (const double g : gr)
                {
                    inRange = inRange && g >= 0.0 && g <= maxCut;
                    if (ratio == 1.0 && g != 0.0)
                        ratioOneZero = false;
                }
                const double expected = sdeq::test::expectedGrDb (fs, 1000.0, amp, 1000.0, 1.0, thr, ratio, maxCut);
                const double mean = meanOfLast (gr, 4800);
                const std::string label = "T " + std::to_string (thr) + " R " + std::to_string (ratio) + " cut " + std::to_string (maxCut);
                const double ripple = sdeq::test::reductionRippleDb (ratio);
                ++runs;

                if (expected + ripple < maxCut)
                {
                    worstFree.add (std::abs (mean - expected), label);
                    ++freePoints;
                }
                else
                {
                    // D-20: the cap clamps the target before the ballistics, so the mean can only
                    // fall short of the oracle, by at most the level-bias budget + ripple / pi.
                    ++adjacentPoints;
                    const double bound = tolDb + ripple / std::numbers::pi;
                    const double shortfall = expected - mean;
                    double peak = 0.0;
                    for (std::size_t i = gr.size() - 4800; i < gr.size(); ++i)
                        peak = std::max (peak, gr[i]);
                    capBound = capBound && std::isfinite (mean) && peak <= maxCut + 1e-9 && shortfall <= bound;
                    if (shortfall > worstShort)
                        where = label;
                    worstShort = std::max (worstShort, shortfall);
                    worstSlack = std::max (worstSlack, shortfall / bound);
                }
            }

    REQUIRE (runs == 72);
    REQUIRE (freePoints >= 3);
    REQUIRE (adjacentPoints >= 3);
    std::printf ("S1 points: %d uncapped, %d cap-adjacent\n", freePoints, adjacentPoints);
    sdeq::test::logCalibration ("dyn band static curve uncapped", worstFree.value, tolDb);
    sdeq::test::logCalibration ("dyn band static curve cap-adjacent (shortfall/bound)", worstSlack, 1.0);
    std::printf ("S1 cap-adjacent worst shortfall %.4f dB at %s\n", worstShort, where.c_str());
    CAPTURE (worstFree.where, where);
    CHECK (worstFree.allFinite);
    CHECK (worstFree.value <= tolDb);
    CHECK (capBound);
    CHECK (inRange);
    CHECK (ratioOneZero);
}

TEST_CASE ("dyn band static gain: audio gain is static minus reduction")
{
    constexpr double fs = 48000.0;
    const double amp = std::pow (10.0, -10.0 / 20.0);
    const auto key = sdeq::test::toneWithFade (1000.0, amp, fs, 24000, 480);
    int runs = 0;

    for (FilterType type : { FilterType::Bell, FilterType::LowShelf, FilterType::HighShelf })
        for (double staticDb : { -6.0, 0.0, 6.0 })
        {
            Band band;
            band.prepare (fs);
            BandParams p = bandParams (type, 1000.0, 1.0, staticDb, -22.0, 4.0, 24.0);
            band.setParams (p);
            runKey (band, key);

            sdeq::dsp::SvfDesign fresh;
            fresh.setup (type, fs, 1000.0, 1.0, staticDb - band.reductionDb());
            CAPTURE (static_cast<int> (type), staticDb);
            CHECK (band.reductionDb() > 3.0);
            CHECK (sameCoeffs (band.audioCoeffs(), fresh.coeffs()));

            p.freqHz = 1200.0;
            band.setParams (p);
            fresh.setup (type, fs, 1200.0, 1.0, staticDb - band.reductionDb());
            CHECK (sameCoeffs (band.audioCoeffs(), fresh.coeffs()));
            ++runs;
        }

    REQUIRE (runs == 9);
}

TEST_CASE ("dyn band sweep: in-range tones cut and far tones do not")
{
    const double amp = std::pow (10.0, -10.0 / 20.0);
    constexpr double tolHigh = 0.1, tolLow = 0.5;
    sdeq::test::WorstError worstHigh, worstLow;
    int runs = 0;
    bool zerosExact = true, covered = true;
    std::string zeroWhere;

    for (double q : { 1.0, 4.0 })
        for (double fs : { 44100.0, 48000.0, 96000.0 })
        {
            const auto bp = sdeq::test::cookbookDesign (sdeq::test::CookbookType::BandPass0dB, fs, 1000.0, q, 0.0);
            const auto n = static_cast<std::size_t> (1.5 * fs);
            bool cutSeen = false;
            int zeroPoints = 0;

            for (double f : sdeq::test::logSpacedFreqs (20.0, 20000.0, 31))
            {
                const auto key = sdeq::test::toneWithFade (f, amp, fs, n, static_cast<std::size_t> (0.01 * fs));
                Band band;
                band.prepare (fs);
                band.setParams (bandParams (FilterType::Bell, 1000.0, q, 0.0, -22.0, 4.0, 24.0));
                const auto gr = runKey (band, key);
                ++runs;

                const double expected = sdeq::test::expectedGrDb (fs, f, amp, 1000.0, q, -22.0, 4.0, 24.0);
                const double levelDb = 20.0 * std::log10 (amp) + sdeq::test::cookbookMagnitudeDb (bp, fs, f);
                const std::string label = "q " + std::to_string (q) + " fs " + std::to_string (fs) + " f " + std::to_string (f);

                const double err = std::abs (meanOfLast (gr, static_cast<std::size_t> (0.1 * fs)) - expected);
                (f >= 1000.0 ? worstHigh : worstLow).add (err, label);
                if (expected > 6.0)
                    cutSeen = true;

                if (levelDb <= -22.0 - 3.0 - 4.0)
                {
                    ++zeroPoints;
                    for (std::size_t i = n - static_cast<std::size_t> (0.2 * fs); i < n; ++i)
                        if (gr[i] != 0.0 && zerosExact)
                        {
                            zerosExact = false;
                            zeroWhere = label;
                        }
                }
            }
            covered = covered && cutSeen && zeroPoints >= 10;
        }

    REQUIRE (runs == 186);
    sdeq::test::logCalibration ("dyn band sweep at or above f_det", worstHigh.value, tolHigh);
    sdeq::test::logCalibration ("dyn band sweep below f_det", worstLow.value, tolLow);
    CAPTURE (worstHigh.where, worstLow.where, zeroWhere);
    CHECK (worstHigh.allFinite);
    CHECK (worstLow.allFinite);
    CHECK (worstHigh.value <= tolHigh);
    CHECK (worstLow.value <= tolLow);
    CHECK (zerosExact);
    CHECK (covered);
}

namespace {

sdeq::dsp::BandParams extremeBandParams()
{
    sdeq::dsp::BandParams p;
    p.enabled = true;
    p.freqHz = 1000.0;
    p.q = 1.0;
    p.thresholdDb = -22.0;
    p.ratio = 4.0;
    p.maxCutDb = 24.0;
    p.attackMs = 5.0;
    p.releaseMs = 5.0;
    return p;
}

} // namespace

TEST_CASE ("dyn band: huge attack and release times are clamped and the band still releases to 0")
{
    constexpr double fs = 48000.0;
    const double amp = std::pow (10.0, -10.0 / 20.0);

    auto p = extremeBandParams();
    p.attackMs = 1e308;
    p.releaseMs = 1e308;
    sdeq::dsp::Band huge;
    huge.prepare (fs);
    huge.setParams (p);
    CHECK (huge.params().attackMs == 10000.0);
    CHECK (huge.params().releaseMs == 10000.0);

    // 10 s release at 48 kHz: 30 time constants is 300 s, so use a shorter clamp-equal check
    // with the release time constant, then silence for long enough to snap.
    const auto tone = runKeyTone (huge, fs, 1000.0, amp, 48000);
    CHECK (tone.back() > 0.0);
    sdeq::dsp::Band fast;
    fast.prepare (fs);
    auto q = extremeBandParams();
    q.attackMs = 1e308;
    q.releaseMs = 1e308;
    fast.setParams (q);
    runKeyTone (fast, fs, 1000.0, amp, 48000);
    // Release 10000 ms: reduction decays by exp(-n / 480000); 480000 * ln(1e7) ~ 7.7e6 samples.
    const auto silence = runKeyTone (fast, fs, 1000.0, 0.0, 9000000);
    CHECK (silence.back() == 0.0);
}

TEST_CASE ("dyn band: threshold below the detector floor is clamped and silence gives no reduction")
{
    constexpr double fs = 48000.0;
    auto p = extremeBandParams();
    p.thresholdDb = -200.0;
    sdeq::dsp::Band band;
    band.prepare (fs);
    band.setParams (p);
    CHECK (band.params().thresholdDb == -100.0);
    const auto gr = runKeyTone (band, fs, 1000.0, 0.0, 4800);
    CHECK (band.reductionDb() == 0.0);
    CHECK (*std::max_element (gr.begin(), gr.end()) == 0.0);
}

TEST_CASE ("dyn band: setTuning with the current tuning is a bit-identical no-op")
{
    constexpr double fs = 48000.0;
    const double amp = std::pow (10.0, -10.0 / 20.0);
    auto p = extremeBandParams();
    p.releaseMs = 200.0;

    auto run = [&] (bool callSetTuning) {
        sdeq::dsp::Band band;
        band.prepare (fs);
        band.setParams (p);
        std::vector<double> all = runKeyTone (band, fs, 1000.0, amp, 4800);
        for (int block = 0; block < 20; ++block)
        {
            if (callSetTuning)
                band.setTuning (sdeq::dsp::DetectorTuning {});
            const auto part = runKeyTone (band, fs, 1000.0, 0.0, 240);
            all.insert (all.end(), part.begin(), part.end());
        }
        return all;
    };
    const auto a = run (false);
    const auto b = run (true);
    REQUIRE (a.size() == b.size());
    bool identical = true;
    for (std::size_t i = 0; i < a.size(); ++i)
        identical = identical && a[i] == b[i];
    CHECK (identical);
    CHECK (a.back() > 0.0); // really mid-release
}
