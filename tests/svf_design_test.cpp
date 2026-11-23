#include <catch2/catch_test_macros.hpp>

#include "dsp/Svf.h"
#include "svf_test_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <numbers>
#include <random>
#include <string>
#include <vector>

// FILT-01 at library level: the four designs, the parameter policy of SvfDesign, and the
// edge cases around it (clamp adjacency, unity, empty input, setter order).

using namespace sdeq::test;
using sdeq::dsp::FilterType;
using sdeq::dsp::makeCoeffs;
using sdeq::dsp::SvfCoeffs;
using sdeq::dsp::SvfDesign;
using sdeq::dsp::SvfState;

namespace {

constexpr FilterType kAllTypes[] { FilterType::Bell, FilterType::LowShelf, FilterType::HighShelf,
                                   FilterType::BandPass };
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();

// Exact field-by-field equality; a NaN in either set makes it false.
bool sameCoeffs (const SvfCoeffs& a, const SvfCoeffs& b)
{
    return a.g == b.g && a.k == b.k && a.a1 == b.a1 && a.a2 == b.a2 && a.a3 == b.a3
           && a.m0 == b.m0 && a.m1 == b.m1 && a.m2 == b.m2;
}

// Counts checks and failures and remembers the first failing label, so a test asserts once.
struct Tally
{
    int checked { 0 };
    int failed { 0 };
    std::string firstFailure;

    void expect (bool ok, const std::string& label)
    {
        ++checked;
        if (ok)
            return;
        if (failed == 0)
            firstFailure = label;
        ++failed;
    }
};

double dbOfMagnitude (double magnitude) { return 20.0 * std::log10 (magnitude); }

} // namespace

TEST_CASE ("svf design: anchors per type")
{
    constexpr double fs = 48000.0, fc = 1000.0;
    constexpr double tolFirstSample = 1e-12; // vs the cookbook b0/a0
    constexpr double tolAnchorDb = 0.01;
    WorstError worstFirst, worstAnchor;
    int configs = 0;

    for (const FilterType type : kAllTypes)
        for (const double q : { 0.7071, 4.0 })
            for (const double gainDb : { -24.0, 24.0 })
            {
                ++configs;
                const std::string label = describe (type, fs, fc, q, gainDb);
                SvfDesign d;
                d.setup (type, fs, fc, q, gainDb);
                const SvfCoeffs c = d.coeffs();
                const Biquad ref = cookbookDesign (toCookbookType (type), fs, fc, q, gainDb);

                const std::size_t n = settleLength (c.g, c.k);
                CAPTURE (label);
                REQUIRE (n >= 1);
                REQUIRE (n <= (1u << 21));
                const std::vector<double> h = impulseResponseDouble (c, n);

                worstFirst.add (std::abs (h[0] - ref.b0 / ref.a0), label);

                const double dbAtFc = 10.0 * std::log10 (goertzelMagSq (h, 2.0 * std::numbers::pi * fc / fs));

                switch (type)
                {
                    case FilterType::Bell:
                        worstAnchor.add (std::abs (dbAtFc - gainDb), label + " at fc");
                        break;

                    case FilterType::LowShelf:
                        worstAnchor.add (std::abs (dbAtFc - gainDb / 2.0), label + " at fc");
                        worstAnchor.add (std::abs (dbOfMagnitude (std::abs (c.m0 + c.m2)) - gainDb), label + " DC");
                        worstAnchor.add (std::abs (dbOfMagnitude (std::abs (c.m0))), label + " Nyquist");
                        break;

                    case FilterType::HighShelf:
                        worstAnchor.add (std::abs (dbAtFc - gainDb / 2.0), label + " at fc");
                        worstAnchor.add (std::abs (dbOfMagnitude (std::abs (c.m0 + c.m2))), label + " DC");
                        worstAnchor.add (std::abs (dbOfMagnitude (std::abs (c.m0)) - gainDb), label + " Nyquist");
                        break;

                    case FilterType::BandPass:
                        worstAnchor.add (std::abs (dbAtFc), label + " at fc");
                        break;
                }
            }

    REQUIRE (configs == 16);

    logCalibration ("svf design: first sample vs cookbook b0/a0", worstFirst.value, tolFirstSample);
    logCalibration ("svf design: anchors (dB)", worstAnchor.value, tolAnchorDb);

    CAPTURE (worstFirst.where, worstFirst.value);
    CHECK (worstFirst.allFinite);
    CHECK (worstFirst.value <= tolFirstSample);

    CAPTURE (worstAnchor.where, worstAnchor.value);
    CHECK (worstAnchor.allFinite);
    CHECK (worstAnchor.value <= tolAnchorDb);
}

TEST_CASE ("svf design: parameter clamps")
{
    Tally t;

    {
        SvfDesign d;
        d.setup (FilterType::Bell, 48000.0, 1000.0, 2.0, 6.0);

        d.setFrequency (1.0);
        t.expect (d.freqHz() == 5.0, "setFrequency(1) -> 5");
        d.setFrequency (1e9);
        t.expect (d.freqHz() == 0.49 * 48000.0, "setFrequency(1e9) -> 0.49 fs");
        d.setQ (0.01);
        t.expect (d.q() == 0.1, "setQ(0.01) -> 0.1");
        d.setQ (100.0);
        t.expect (d.q() == 18.0, "setQ(100) -> 18");
        d.setGainDb (100.0);
        t.expect (d.gainDb() == 48.0, "setGainDb(100) -> 48");
        d.setGainDb (-100.0);
        t.expect (d.gainDb() == -48.0, "setGainDb(-100) -> -48");

        // values inside the ranges, edges included, are stored untouched
        d.setFrequency (5.0);
        t.expect (d.freqHz() == 5.0, "setFrequency(5) edge");
        d.setFrequency (20000.0);
        t.expect (d.freqHz() == 20000.0, "setFrequency(20000)");
        d.setQ (0.1);
        t.expect (d.q() == 0.1, "setQ(0.1) edge");
        d.setQ (18.0);
        t.expect (d.q() == 18.0, "setQ(18) edge");
        d.setGainDb (-48.0);
        t.expect (d.gainDb() == -48.0, "setGainDb(-48) edge");
        d.setGainDb (48.0);
        t.expect (d.gainDb() == 48.0, "setGainDb(48) edge");
        d.setGainDb (-3.5);
        t.expect (d.gainDb() == -3.5, "setGainDb(-3.5)");
    }

    // At or beyond an edge gives coefficients identical to exactly at the edge, through
    // SvfDesign and through makeCoeffs, for every type and sample rate.
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
        for (const FilterType type : kAllTypes)
        {
            const std::string label = describe (type, fs, 0.0, 0.0, 0.0);
            constexpr double q = 2.0, gainDb = 9.0;
            const double hiEdge = 0.49 * fs;

            SvfDesign atHigh, beyondHigh, atLow, beyondLow;
            atHigh.setup (type, fs, hiEdge, q, gainDb);
            beyondHigh.setup (type, fs, 1e9, q, gainDb);
            atLow.setup (type, fs, 5.0, q, gainDb);
            beyondLow.setup (type, fs, 1.0, q, gainDb);
            t.expect (atHigh.freqHz() == hiEdge, label + " high edge stored");
            t.expect (sameCoeffs (atHigh.coeffs(), beyondHigh.coeffs()), label + " SvfDesign high edge");
            t.expect (sameCoeffs (atLow.coeffs(), beyondLow.coeffs()), label + " SvfDesign low edge");

            SvfDesign viaSetter;
            viaSetter.setup (type, fs, 1000.0, q, gainDb);
            viaSetter.setFrequency (1e9);
            t.expect (sameCoeffs (atHigh.coeffs(), viaSetter.coeffs()), label + " setFrequency high edge");

            t.expect (sameCoeffs (makeCoeffs (type, fs, hiEdge, q, gainDb), makeCoeffs (type, fs, 1e9, q, gainDb)),
                      label + " makeCoeffs high edge");
            t.expect (sameCoeffs (makeCoeffs (type, fs, 5.0, q, gainDb), makeCoeffs (type, fs, 0.001, q, gainDb)),
                      label + " makeCoeffs low edge");
            t.expect (sameCoeffs (makeCoeffs (type, fs, 1000.0, 0.1, gainDb), makeCoeffs (type, fs, 1000.0, 0.01, gainDb)),
                      label + " makeCoeffs Q low edge");
            t.expect (sameCoeffs (makeCoeffs (type, fs, 1000.0, 18.0, gainDb), makeCoeffs (type, fs, 1000.0, 100.0, gainDb)),
                      label + " makeCoeffs Q high edge");
            t.expect (sameCoeffs (makeCoeffs (type, fs, 1000.0, q, 48.0), makeCoeffs (type, fs, 1000.0, q, 100.0)),
                      label + " makeCoeffs gain high edge");
            t.expect (sameCoeffs (makeCoeffs (type, fs, 1000.0, q, -48.0), makeCoeffs (type, fs, 1000.0, q, -100.0)),
                      label + " makeCoeffs gain low edge");
        }

    // A kept frequency is re-clamped when the sample rate drops under it.
    {
        SvfDesign d;
        d.setup (FilterType::Bell, 96000.0, 40000.0, 1.0, 0.0);
        t.expect (d.freqHz() == 40000.0, "40 kHz is valid at 96 kHz");
        d.setup (FilterType::Bell, 44100.0, kNaN, 1.0, 0.0);
        t.expect (d.freqHz() == 0.49 * 44100.0, "kept frequency re-clamped to the new rate");
        t.expect (sameCoeffs (d.coeffs(), makeCoeffs (FilterType::Bell, 44100.0, 0.49 * 44100.0, 1.0, 0.0)),
                  "coeffs follow the re-clamped frequency");
    }

    CAPTURE (t.firstFailure, t.failed, t.checked);
    REQUIRE (t.checked > 0);
    CHECK (t.failed == 0);
}

TEST_CASE ("svf design: non-finite parameters keep previous value")
{
    Tally t;

    for (const double bad : { kNaN, kInf, -kInf })
    {
        const std::string tag = std::to_string (bad);
        SvfDesign d;
        d.setup (FilterType::LowShelf, 48000.0, 2000.0, 3.0, -7.0);

        // The valid values must take effect first, or setters that ignore everything would pass.
        t.expect (d.type() == FilterType::LowShelf && d.sampleRate() == 48000.0 && d.freqHz() == 2000.0
                      && d.q() == 3.0 && d.gainDb() == -7.0,
                  tag + " setup applies finite values");
        const SvfCoeffs before = d.coeffs();
        t.expect (sameCoeffs (before, makeCoeffs (FilterType::LowShelf, 48000.0, 2000.0, 3.0, -7.0)),
                  tag + " setup matches makeCoeffs");

        d.setFrequency (bad);
        t.expect (d.freqHz() == 2000.0 && sameCoeffs (d.coeffs(), before), tag + " setFrequency");
        d.setQ (bad);
        t.expect (d.q() == 3.0 && sameCoeffs (d.coeffs(), before), tag + " setQ");
        d.setGainDb (bad);
        t.expect (d.gainDb() == -7.0 && sameCoeffs (d.coeffs(), before), tag + " setGainDb");

        d.setup (FilterType::LowShelf, bad, 2000.0, 3.0, -7.0);
        t.expect (d.sampleRate() == 48000.0 && sameCoeffs (d.coeffs(), before), tag + " setup sampleRate");
        d.setup (FilterType::LowShelf, 48000.0, bad, 3.0, -7.0);
        t.expect (d.freqHz() == 2000.0 && sameCoeffs (d.coeffs(), before), tag + " setup freqHz");
        d.setup (FilterType::LowShelf, 48000.0, 2000.0, bad, -7.0);
        t.expect (d.q() == 3.0 && sameCoeffs (d.coeffs(), before), tag + " setup q");
        d.setup (FilterType::LowShelf, 48000.0, 2000.0, 3.0, bad);
        t.expect (d.gainDb() == -7.0 && sameCoeffs (d.coeffs(), before), tag + " setup gainDb");

        // The state never sees a NaN: an impulse through the unchanged coefficients stays finite.
        std::vector<float> y (512, 0.0f);
        y[0] = 1.0f;
        SvfState s;
        sdeq::dsp::process (d.coeffs(), s, y.data(), static_cast<int> (y.size()));
        t.expect (std::all_of (y.begin(), y.end(), [] (float v) { return std::isfinite (v); }),
                  tag + " output finite");
    }

    for (const double badRate : { 0.0, -48000.0 })
    {
        SvfDesign d;
        d.setup (FilterType::HighShelf, 48000.0, 2000.0, 3.0, 5.0);
        const SvfCoeffs before = d.coeffs();
        d.setup (FilterType::HighShelf, badRate, 2000.0, 3.0, 5.0);
        t.expect (d.sampleRate() == 48000.0 && sameCoeffs (d.coeffs(), before),
                  "sampleRate " + std::to_string (badRate) + " ignored");
    }

    CAPTURE (t.firstFailure, t.failed, t.checked);
    REQUIRE (t.checked > 0);
    CHECK (t.failed == 0);
}

TEST_CASE ("svf design: zero dB is bit-exact unity")
{
    std::mt19937 rng (12345);
    std::uniform_real_distribution<float> dist (-1.0f, 1.0f);
    std::vector<float> noise (10000);
    for (float& v : noise)
        v = dist (rng);

    const auto runs = [&] (const SvfCoeffs& c)
    {
        std::vector<float> y = noise;
        SvfState s;
        sdeq::dsp::process (c, s, y.data(), static_cast<int> (y.size()));
        return y;
    };
    const auto identical = [&] (const std::vector<float>& y)
    {
        // NaN compares unequal, so it counts as a mismatch
        return std::equal (y.begin(), y.end(), noise.begin(), [] (float a, float b) { return a == b; });
    };

    Tally t;
    for (const FilterType type : { FilterType::Bell, FilterType::LowShelf, FilterType::HighShelf })
        for (const double fc : { 100.0, 1000.0, 10000.0 })
            for (const double q : { 0.7071, 8.0 })
            {
                const std::string label = describe (type, 48000.0, fc, q, 0.0);
                SvfDesign d;
                d.setup (type, 48000.0, fc, q, 0.0);
                t.expect (identical (runs (d.coeffs())), label + " 0 dB is unity");

                // paired with a boost, so a pass-through stub cannot satisfy the test
                d.setGainDb (24.0);
                t.expect (! identical (runs (d.coeffs())), label + " +24 dB changes the signal");

                // and the gain-only path returns to exact unity
                d.setGainDb (0.0);
                t.expect (identical (runs (d.coeffs())), label + " back to 0 dB is unity");
            }

    CAPTURE (t.firstFailure, t.failed, t.checked);
    REQUIRE (t.checked == 54);
    CHECK (t.failed == 0);
}

TEST_CASE ("svf design: setter order does not matter")
{
    constexpr double fs = 48000.0;
    const SvfCoeffs expected = makeCoeffs (FilterType::HighShelf, fs, 3000.0, 2.0, -9.0);

    Tally t;
    // Teeth: the target is a real design, not the pass-through a stub would also produce.
    t.expect (! sameCoeffs (expected, SvfCoeffs {}), "target design is not a pass-through");
    t.expect (! sameCoeffs (expected, SvfDesign {}.coeffs()), "target design differs from the defaults");

    SvfDesign oneCall;
    oneCall.setup (FilterType::HighShelf, fs, 3000.0, 2.0, -9.0);
    t.expect (sameCoeffs (oneCall.coeffs(), expected), "single setup call");

    // every order of the four setters, starting from the defaults
    std::array<int, 4> order { 0, 1, 2, 3 };
    do
    {
        SvfDesign d;
        std::string label = "order";
        for (const int step : order)
        {
            label += " " + std::to_string (step);
            switch (step)
            {
                case 0: d.setType (FilterType::HighShelf); break;
                case 1: d.setFrequency (3000.0); break;
                case 2: d.setQ (2.0); break;
                default: d.setGainDb (-9.0); break;
            }
        }
        t.expect (sameCoeffs (d.coeffs(), expected), label);
    } while (std::next_permutation (order.begin(), order.end()));

    CAPTURE (t.firstFailure, t.failed, t.checked);
    REQUIRE (t.checked == 27);
    CHECK (t.failed == 0);
}

TEST_CASE ("svf design: gain-only update equals full design")
{
    constexpr double fs = 48000.0, fc = 1000.0, q = 2.0;
    Tally t;

    for (const FilterType type : kAllTypes)
    {
        SvfDesign d;
        d.setup (type, fs, fc, q, -24.0);
        const SvfCoeffs atMinus24 = d.coeffs();

        for (int step = 0; step <= 48; ++step) // -24 up to +24 dB in 1 dB steps
        {
            const double gainDb = -24.0 + step;
            d.setGainDb (gainDb);
            t.expect (sameCoeffs (d.coeffs(), makeCoeffs (type, fs, fc, q, gainDb)),
                      describe (type, fs, fc, q, gainDb) + " up");
        }

        // Teeth: gain really moves the coefficients (every type but the band-pass, which has
        // no gain), so comparing two untouched pass-throughs cannot satisfy the test.
        t.expect (type == FilterType::BandPass || ! sameCoeffs (d.coeffs(), atMinus24),
                  describe (type, fs, fc, q, 0.0) + " gain changes the coefficients");
        t.expect (! sameCoeffs (d.coeffs(), SvfCoeffs {}),
                  describe (type, fs, fc, q, 0.0) + " design is not a pass-through");
        for (int step = 48; step >= 0; --step) // and back down
        {
            const double gainDb = -24.0 + step;
            d.setGainDb (gainDb);
            t.expect (sameCoeffs (d.coeffs(), makeCoeffs (type, fs, fc, q, gainDb)),
                      describe (type, fs, fc, q, gainDb) + " down");
        }
    }

    CAPTURE (t.firstFailure, t.failed, t.checked);
    REQUIRE (t.checked == 4 * 100);
    CHECK (t.failed == 0);
}

TEST_CASE ("svf design: empty process is a no-op")
{
    SvfDesign d;
    d.setup (FilterType::Bell, 48000.0, 1000.0, 2.0, 12.0);

    // warm the state so a stray write would be visible
    SvfState s;
    std::vector<float> warm (64, 0.5f);
    sdeq::dsp::process (d.coeffs(), s, warm.data(), static_cast<int> (warm.size()));
    REQUIRE ((s.ic1eq != 0.0 || s.ic2eq != 0.0));

    const SvfState before = s;
    float buf[4] { 1.0f, 2.0f, 3.0f, 4.0f };
    sdeq::dsp::process (d.coeffs(), s, nullptr, 64);
    sdeq::dsp::process (d.coeffs(), s, buf, 0);
    sdeq::dsp::process (d.coeffs(), s, buf, -5);

    CHECK (std::memcmp (&s, &before, sizeof (SvfState)) == 0);
    CHECK ((buf[0] == 1.0f && buf[1] == 2.0f && buf[2] == 3.0f && buf[3] == 4.0f));
}

TEST_CASE ("svf design: stereo channels are isolated")
{
    SvfDesign d;
    d.setup (FilterType::Bell, 48000.0, 1000.0, 2.0, 12.0);
    constexpr std::size_t n = 512;

    SvfState left, right;
    std::vector<float> l (n, 0.0f), r (n, 0.0f);
    l[0] = 1.0f;
    sdeq::dsp::process (d.coeffs(), left, l.data(), static_cast<int> (n));
    sdeq::dsp::process (d.coeffs(), right, r.data(), static_cast<int> (n));

    CHECK (right.ic1eq == 0.0);
    CHECK (right.ic2eq == 0.0);
    CHECK (std::all_of (r.begin(), r.end(), [] (float v) { return v == 0.0f; }));

    // the left channel did respond, so the silence on the right is not a dead filter
    CHECK ((left.ic1eq != 0.0 || left.ic2eq != 0.0));
    CHECK (l[1] != 0.0f);

    // one coefficient set, two states: the same impulse on the right gives the left response
    SvfState right2;
    std::vector<float> r2 (n, 0.0f);
    r2[0] = 1.0f;
    sdeq::dsp::process (d.coeffs(), right2, r2.data(), static_cast<int> (n));
    CHECK (r2 == l);
}

TEST_CASE ("svf design: defaults are bell 48 kHz 1 kHz Q 0.7071 0 dB")
{
    const SvfDesign d;
    CHECK (d.type() == FilterType::Bell);
    CHECK (d.sampleRate() == 48000.0);
    CHECK (d.freqHz() == 1000.0);
    CHECK (d.q() == 0.7071);
    CHECK (d.gainDb() == 0.0);
    CHECK (sameCoeffs (d.coeffs(), makeCoeffs (FilterType::Bell, 48000.0, 1000.0, 0.7071, 0.0)));
}
