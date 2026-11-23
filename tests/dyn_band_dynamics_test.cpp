#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <string>
#include <vector>

#include "dsp/Band.h"
#include "dsp/Svf.h"
#include "dsp_test_utils.h"
#include "dyn_test_helpers.h"
#include "dyn_test_utils.h"

namespace {

using sdeq::dsp::Band;
using sdeq::dsp::BandParams;
using sdeq::dsp::FilterType;

constexpr double kPi = std::numbers::pi;
constexpr double kRiseFrac = 1.0 - 0.36787944117144233; // 1 - 1/e
constexpr double kFallFrac = 0.36787944117144233;       // 1/e

BandParams makeParams (FilterType type, double fc, double q, double thr, double ratio, double maxCut,
                       double attackMs, double releaseMs)
{
    BandParams p;
    p.enabled = true;
    p.type = type;
    p.freqHz = fc;
    p.q = q;
    p.gainDb = 0.0;
    p.thresholdDb = thr;
    p.ratio = ratio;
    p.maxCutDb = maxCut;
    p.attackMs = attackMs;
    p.releaseMs = releaseMs;
    p.externalKey = false;
    p.detectorFollowsBand = true;
    return p;
}

std::vector<double> sine (double f, double amp, double fs, std::size_t n)
{
    std::vector<double> x (n);
    for (std::size_t i = 0; i < n; ++i)
        x[i] = amp * std::sin (2.0 * kPi * f * static_cast<double> (i) / fs);
    return x;
}

// Sine gated on for onSamples then zeros up to n.
std::vector<double> gatedSine (double f, double amp, double fs, std::size_t onSamples, std::size_t n)
{
    std::vector<double> x = sine (f, amp, fs, n);
    for (std::size_t i = onSamples; i < n; ++i)
        x[i] = 0.0;
    return x;
}

double meanRange (const std::vector<double>& v, std::size_t from, std::size_t to)
{
    double s = 0.0;
    for (std::size_t i = from; i < to; ++i)
        s += v[i];
    return s / static_cast<double> (to - from);
}

double attackMsOf (const std::vector<double>& gr, std::size_t onSamples, double fs)
{
    const std::size_t tail = static_cast<std::size_t> (0.1 * fs);
    const double rss = meanRange (gr, onSamples - tail, onSamples);
    return (sdeq::test::crossingTime (gr, 0, kRiseFrac * rss, true) + 1.0) / fs * 1000.0;
}

double releaseMsOf (const std::vector<double>& gr, std::size_t onSamples, double fs)
{
    return (sdeq::test::crossingTime (gr, onSamples, kFallFrac * gr[onSamples - 1], false) + 1.0) / fs * 1000.0;
}

} // namespace

TEST_CASE ("dyn oracle: thd of a pure sine is negligible")
{
    constexpr double fs = 48000.0;
    const std::vector<double> y = sine (60.0, 0.3, fs, static_cast<std::size_t> (3.0 * fs));
    const double thd = sdeq::test::thdDb (y, 60.0, fs, static_cast<std::size_t> (2.0 * fs));
    CAPTURE (thd);
    CHECK (thd <= -100.0);
}

TEST_CASE ("dyn oracle: thd of a known harmonic")
{
    constexpr double fs = 48000.0;
    const std::size_t n = static_cast<std::size_t> (3.0 * fs);
    std::vector<double> y = sine (60.0, 0.3, fs, n);
    const std::vector<double> h3 = sine (180.0, 0.003, fs, n);
    for (std::size_t i = 0; i < n; ++i)
        y[i] += h3[i];
    const double thd = sdeq::test::thdDb (y, 60.0, fs, static_cast<std::size_t> (2.0 * fs));
    CAPTURE (thd);
    CHECK (std::abs (thd - (-40.0)) <= 0.01);
}

TEST_CASE ("dyn band step: attack and release times match the settings")
{
    const double amp = std::pow (10.0, -10.0 / 20.0);
    const double rates[3] = { 44100.0, 48000.0, 96000.0 };
    const double settings[7][2] = { { 20, 20 }, { 300, 300 }, { 20, 100 }, { 20, 300 }, { 50, 100 }, { 50, 300 }, { 300, 100 } };

    int runs = 0;
    double worstAtk = 0.0, worstRel = 0.0, worstSymSpread = 0.0, worstAsymSpread = 0.0;
    std::string where;

    for (const auto& s : settings)
    {
        double atkMin = 1e9, atkMax = -1e9, relMin = 1e9, relMax = -1e9;
        for (double fs : rates)
        {
            const std::size_t on = static_cast<std::size_t> (2.5 * fs);
            const std::size_t n = static_cast<std::size_t> (5.0 * fs);
            Band band;
            band.prepare (fs);
            band.setParams (makeParams (FilterType::Bell, 4000.0, 1.0, -22.0, 4.0, 24.0, s[0], s[1]));
            const auto tr = sdeq::test::runBand (band, gatedSine (4000.0, amp, fs, on, n), nullptr);
            ++runs;

            const double atk = attackMsOf (tr.gr, on, fs);
            const double rel = releaseMsOf (tr.gr, on, fs);
            const double ea = std::abs (atk - s[0]) / s[0];
            const double er = std::abs (rel - s[1]) / s[1];
            if (! std::isfinite (ea) || ! std::isfinite (er))
            {
                worstAtk = worstRel = std::numeric_limits<double>::infinity();
                where = "nonfinite";
            }
            if (std::isfinite (ea) && ea > worstAtk) { worstAtk = ea; where = "atk " + std::to_string (s[0]) + " fs " + std::to_string (fs); }
            if (std::isfinite (er) && er > worstRel) { worstRel = er; }
            atkMin = std::min (atkMin, atk); atkMax = std::max (atkMax, atk);
            relMin = std::min (relMin, rel); relMax = std::max (relMax, rel);
        }
        // D-21: symmetric settings prove rate independence (ms); asymmetric settings carry the
        // branch-switching bias of the 2 f_det ripple, bounded as a fraction of the setting.
        if (s[0] == s[1])
            worstSymSpread = std::max ({ worstSymSpread, atkMax - atkMin, relMax - relMin });
        else
            worstAsymSpread = std::max ({ worstAsymSpread, (atkMax - atkMin) / s[0], (relMax - relMin) / s[1] });
    }
    REQUIRE (runs == 21);

    sdeq::test::logCalibration ("dyn band step attack error", worstAtk, 0.10);
    sdeq::test::logCalibration ("dyn band step release error", worstRel, 0.10);
    sdeq::test::logCalibration ("dyn band step symmetric rate spread ms", worstSymSpread, 0.05);
    sdeq::test::logCalibration ("dyn band step asymmetric rate spread fraction", worstAsymSpread, 0.01);
    CAPTURE (where);
    CHECK (worstAtk <= 0.10);
    CHECK (worstRel <= 0.10);
    CHECK (worstSymSpread <= 0.05);
    CHECK (worstAsymSpread <= 0.01);
}

TEST_CASE ("dyn band step: low-frequency attack floor")
{
    const double amp = std::pow (10.0, -10.0 / 20.0);
    double worstMin = 1e9;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        const std::size_t on = static_cast<std::size_t> (2.0 * fs);
        Band band;
        band.prepare (fs);
        band.setParams (makeParams (FilterType::Bell, 60.0, 1.0, -22.0, 4.0, 24.0, 1.0, 100.0));
        const auto tr = sdeq::test::runBand (band, sine (60.0, amp, fs, on), nullptr);
        const double atk = attackMsOf (tr.gr, on, fs);
        std::printf ("CALIBRATION lf attack floor fs=%.0f measured_ms=%.3f\n", fs, atk);
        REQUIRE (std::isfinite (atk));
        worstMin = std::min (worstMin, atk);
    }
    CHECK (worstMin >= 16.0);
}

TEST_CASE ("dyn band step: silent key never reduces")
{
    constexpr double fs = 48000.0;
    Band band;
    band.prepare (fs);
    band.setParams (makeParams (FilterType::Bell, 4000.0, 1.0, -22.0, 4.0, 24.0, 20.0, 100.0));
    const std::vector<double> zeros (static_cast<std::size_t> (fs), 0.0);
    const auto tr = sdeq::test::runBand (band, zeros, nullptr);
    bool allZero = true;
    for (double g : tr.gr)
        allZero = allZero && g == 0.0;
    CHECK (allZero);

    Band b2;
    b2.prepare (fs);
    b2.setParams (makeParams (FilterType::Bell, 4000.0, 1.0, -22.0, 4.0, 24.0, 20.0, 100.0));
    bool allZero2 = true;
    for (int i = 0; i < 48000; ++i)
    {
        b2.updateGain (nullptr, 0);
        allZero2 = allZero2 && b2.reductionDb() == 0.0;
    }
    CHECK (allZero2);
}

namespace {

struct ThdResult
{
    double thd;     // dB
    double pkpk;    // dB
    double meanGr;  // dB
};

ThdResult runThd (double fs, double attackMs, double releaseMs, const sdeq::dsp::DetectorTuning* tuning)
{
    const double amp = std::pow (10.0, -10.0 / 20.0);
    const std::size_t n = static_cast<std::size_t> (3.0 * fs);
    const std::vector<double> x = sine (60.0, amp, fs, n);

    Band band;
    band.prepare (fs);
    if (tuning != nullptr)
        band.setTuning (*tuning);
    band.setParams (makeParams (FilterType::Bell, 60.0, 1.0, -16.0, 20.0, 24.0, attackMs, releaseMs));
    const auto tr = sdeq::test::runBand (band, x, &x);

    const std::size_t last = static_cast<std::size_t> (2.0 * fs);
    const auto mm = std::minmax_element (tr.gr.begin() + static_cast<std::ptrdiff_t> (last), tr.gr.end());
    return { sdeq::test::thdDb (tr.out, 60.0, fs, last), *mm.second - *mm.first, meanRange (tr.gr, last, n) };
}

} // namespace

TEST_CASE ("dyn band thd: 60 Hz key cuts without distortion")
{
    const double settings[3][2] = { { 10, 100 }, { 0.5, 5 }, { 0.1, 1 } };
    int runs = 0;
    double worstThdLin = 0.0, worstPkPk = 0.0, minMean = 1e9;
    for (const auto& s : settings)
        for (double fs : { 44100.0, 48000.0, 96000.0 })
        {
            const ThdResult r = runThd (fs, s[0], s[1], nullptr);
            ++runs;
            std::printf ("CALIBRATION thd setting=%.1f/%.0f fs=%.0f thd_db=%.2f pkpk_db=%.4f meanGR=%.3f\n",
                         s[0], s[1], fs, r.thd, r.pkpk, r.meanGr);
            worstThdLin = std::max (worstThdLin, std::pow (10.0, r.thd / 20.0));
            worstPkPk = std::max (worstPkPk, r.pkpk);
            minMean = std::min (minMean, r.meanGr);
        }
    REQUIRE (runs == 9);
    sdeq::test::logCalibration ("dyn band thd ratio", worstThdLin, 0.01);
    sdeq::test::logCalibration ("dyn band thd pkpk dB", worstPkPk, 0.5);
    CHECK (worstThdLin <= 0.01);
    CHECK (worstPkPk <= 0.5);
    CHECK (minMean > 3.0);
}

TEST_CASE ("dyn band thd: floors have teeth")
{
    const sdeq::dsp::DetectorTuning off { 0.0, 0.2, 0.0 };
    const ThdResult r = runThd (48000.0, 0.1, 1.0, &off);
    std::printf ("CALIBRATION thd teeth floors-off thd_db=%.2f pkpk_db=%.3f\n", r.thd, r.pkpk);
    CHECK (r.thd > -40.0);
}

namespace {

bool sameCoeffs (const sdeq::dsp::SvfCoeffs& a, const sdeq::dsp::SvfCoeffs& b)
{
    return a.g == b.g && a.k == b.k && a.a1 == b.a1 && a.a2 == b.a2 && a.a3 == b.a3
           && a.m0 == b.m0 && a.m1 == b.m1 && a.m2 == b.m2;
}

BandParams independentBand (double detHz)
{
    BandParams p = makeParams (FilterType::Bell, 1000.0, 2.0, -20.0, 4.0, 24.0, 20.0, 20.0);
    p.detectorFollowsBand = false;
    p.detectorFreqHz = detHz;
    return p;
}

} // namespace

TEST_CASE ("dyn band detector freq: independent detector moves where the band listens")
{
    constexpr double fs = 48000.0;
    const double amp = std::pow (10.0, -10.0 / 20.0);
    const std::size_t n = static_cast<std::size_t> (1.5 * fs);

    Band a;
    a.prepare (fs);
    a.setParams (independentBand (4000.0));
    const auto ta = sdeq::test::runBand (a, sine (4000.0, amp, fs, n), nullptr);
    const double meanGr = meanRange (ta.gr, n - static_cast<std::size_t> (0.1 * fs), n);
    const double expected = sdeq::test::expectedGrDb (fs, 4000.0, amp, 4000.0, 2.0, -20.0, 4.0, 24.0);
    sdeq::test::logCalibration ("dyn band detector freq 4k key dB", std::abs (meanGr - expected), 0.1);
    CAPTURE (meanGr, expected);
    CHECK (std::abs (meanGr - expected) <= 0.1);
    CHECK (meanGr > 6.0);

    Band b;
    b.prepare (fs);
    b.setParams (independentBand (4000.0));
    const auto tb = sdeq::test::runBand (b, sine (1000.0, amp, fs, n), nullptr);
    bool allZero = true;
    for (std::size_t i = n - static_cast<std::size_t> (0.5 * fs); i < n; ++i)
        allZero = allZero && tb.gr[i] == 0.0;
    CHECK (allZero);
    CHECK (b.detectorHz() == 4000.0);
}

TEST_CASE ("dyn band detector freq: cut position is unchanged")
{
    constexpr double fs = 48000.0;
    const double keyAmp = std::pow (10.0, -10.0 / 20.0);
    const double pAmp = std::pow (10.0, -40.0 / 20.0);
    const std::size_t n = static_cast<std::size_t> (1.5 * fs);
    const std::size_t from = n - static_cast<std::size_t> (0.5 * fs);

    std::vector<double> main = sine (1000.0, pAmp, fs, n);
    const std::vector<double> p4 = sine (4000.0, pAmp, fs, n);
    for (std::size_t i = 0; i < n; ++i)
        main[i] += p4[i];

    Band band;
    band.prepare (fs);
    band.setParams (independentBand (4000.0));
    const auto tr = sdeq::test::runBand (band, sine (4000.0, keyAmp, fs, n), &main);
    const double meanGr = meanRange (tr.gr, from, n);

    auto gainDb = [&] (double f) {
        const double w = 2.0 * kPi * f / fs;
        return 20.0 * std::log10 (sdeq::test::sineAmplitude (tr.out, w, from) / sdeq::test::sineAmplitude (main, w, from));
    };
    const double g1 = gainDb (1000.0);
    const double g4 = gainDb (4000.0);
    const double exp4 = sdeq::test::cookbookMagnitudeDb (
        sdeq::test::cookbookDesign (sdeq::test::CookbookType::Peaking, fs, 1000.0, 2.0, -meanGr), fs, 4000.0);

    sdeq::test::logCalibration ("dyn band detector freq 1k probe dB", std::abs (g1 + meanGr), 0.2);
    sdeq::test::logCalibration ("dyn band detector freq 4k probe dB", std::abs (g4 - exp4), 0.1);
    CAPTURE (meanGr, g1, g4, exp4);
    CHECK (std::abs (g1 + meanGr) <= 0.2);
    CHECK (std::abs (g4 - exp4) <= 0.1);
    CHECK (std::abs (g4) < meanGr / 3.0);
}

TEST_CASE ("dyn band detector freq: audio coefficients ignore the detector")
{
    constexpr double fs = 48000.0;
    Band a, b;
    a.prepare (fs);
    b.prepare (fs);
    a.setParams (independentBand (4000.0));
    b.setParams (independentBand (250.0));
    for (int i = 0; i < 1000; ++i)
    {
        a.updateGain (nullptr, 0);
        b.updateGain (nullptr, 0);
    }
    sdeq::dsp::SvfDesign ref;
    ref.setup (FilterType::Bell, fs, 1000.0, 2.0, 0.0);
    CHECK (sameCoeffs (a.audioCoeffs(), b.audioCoeffs()));
    CHECK (sameCoeffs (a.audioCoeffs(), ref.coeffs()));
    CHECK (a.detectorHz() == 4000.0);
    CHECK (b.detectorHz() == 250.0);
}

TEST_CASE ("dyn band detector freq: following equals an equal independent frequency")
{
    constexpr double fs = 48000.0;
    BandParams pa = makeParams (FilterType::Bell, 1000.0, 2.0, -30.0, 4.0, 24.0, 10.0, 80.0);
    BandParams pb = pa;
    pb.detectorFollowsBand = false;
    pb.detectorFreqHz = 1000.0;

    std::vector<double> key = sdeq::test::whiteNoise (48000, 21);
    for (double& v : key)
        v *= 0.5;

    Band a, b;
    a.prepare (fs);
    b.prepare (fs);
    a.setParams (pa);
    b.setParams (pb);
    const auto ta = sdeq::test::runBand (a, key, nullptr);
    const auto tb = sdeq::test::runBand (b, key, nullptr);
    CHECK (ta.gr == tb.gr);
    CHECK (ta.level == tb.level);
    CHECK (*std::max_element (ta.gr.begin(), ta.gr.end()) > 0.5);
}

TEST_CASE ("dyn band detector freq: non-finite detector frequency keeps the previous value")
{
    Band band;
    band.prepare (48000.0);
    band.setParams (independentBand (4000.0));
    BandParams p = independentBand (std::numeric_limits<double>::quiet_NaN());
    band.setParams (p);
    CHECK (band.detectorHz() == 4000.0);
    p.detectorFreqHz = std::numeric_limits<double>::infinity();
    band.setParams (p);
    CHECK (band.detectorHz() == 4000.0);
}

TEST_CASE ("dyn band detector freq: parameter order does not matter")
{
    constexpr double fs = 48000.0;
    BandParams p1 = makeParams (FilterType::Bell, 1000.0, 1.0, -24.0, 3.0, 12.0, 10.0, 80.0);
    p1.gainDb = 3.0;
    BandParams p2 = makeParams (FilterType::LowShelf, 300.0, 0.7, -30.0, 2.0, 9.0, 30.0, 200.0);
    p2.gainDb = -2.0;
    p2.detectorFollowsBand = false;
    p2.detectorFreqHz = 2500.0;
    BandParams p3 = makeParams (FilterType::Bell, 2000.0, 1.5, -26.0, 4.0, 15.0, 15.0, 120.0);
    p3.gainDb = 2.0;
    p3.detectorFollowsBand = false;
    p3.detectorFreqHz = 800.0;

    Band x, y;
    x.prepare (fs);
    y.prepare (fs);
    x.setParams (p1);
    x.setParams (p3);
    y.setParams (p1);
    y.setParams (p2);
    y.setParams (p3);
    CHECK (sameCoeffs (x.audioCoeffs(), y.audioCoeffs()));

    const std::vector<double> key = sdeq::test::whiteNoise (24000, 5);
    const auto tx = sdeq::test::runBand (x, key, &key);
    const auto ty = sdeq::test::runBand (y, key, &key);
    CHECK (tx.gr == ty.gr);
    CHECK (tx.out == ty.out);
    CHECK (sameCoeffs (x.audioCoeffs(), y.audioCoeffs()));
}
