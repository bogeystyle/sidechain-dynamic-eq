#pragma once

#include <cmath>

namespace sdeq::dsp {

enum class FilterType { Bell, LowShelf, HighShelf, BandPass };

// Cytomic TPT state-variable filter, one set shared by every channel.
// Output is y = m0*x + m1*band + m2*low. A default-constructed SvfCoeffs is an exact
// pass-through. Coefficients and state are double; only the I/O of process() is float.
struct SvfCoeffs { double g{}, k{}, a1{}, a2{}, a3{}, m0{1.0}, m1{}, m2{}; };

// Per-channel state: the two integrator node voltages.
struct SvfState { double ic1eq{}, ic2eq{}; };

// Designs one band. Q is the RBJ cookbook Q form. gainDb is ignored by BandPass, which is
// the 0 dB-peak band-pass. Frequency, Q and gain are clamped to the SvfDesign ranges below.
// Inputs must be finite with sampleRate > 0; SvfDesign does that sanitizing.
SvfCoeffs makeCoeffs (FilterType type, double sampleRate, double freqHz, double q, double gainDb) noexcept;

// One sample for one channel. States below 1e-30 snap to exact 0 so the tail of a decay
// never reaches the denormal range; the floating-point control register is never touched.
// A non-finite input sample is treated as silence, and a non-finite state (overflow or a
// corrupted caller state) resets to zero and outputs 0 for that sample, so bad host audio
// can never latch the band into NaN. Finite inputs take the same arithmetic as before.
inline double tick (const SvfCoeffs& c, SvfState& s, double x) noexcept
{
    if (! std::isfinite (x))
        x = 0.0;

    const double v3 = x - s.ic2eq;
    const double v1 = c.a1 * s.ic1eq + c.a2 * v3;
    const double v2 = s.ic2eq + c.a2 * s.ic1eq + c.a3 * v3;
    s.ic1eq = 2.0 * v1 - s.ic1eq;
    s.ic2eq = 2.0 * v2 - s.ic2eq;

    if (! std::isfinite (s.ic1eq) || ! std::isfinite (s.ic2eq))
    {
        s = {};
        return 0.0;
    }

    if (std::abs (s.ic1eq) < 1e-30)
        s.ic1eq = 0.0;
    if (std::abs (s.ic2eq) < 1e-30)
        s.ic2eq = 0.0;

    return c.m0 * x + c.m1 * v1 + c.m2 * v2;
}

// In-place float wrapper around tick(). A null pointer or numSamples <= 0 does nothing,
// and the state is left untouched.
inline void process (const SvfCoeffs& c, SvfState& s, float* samples, int numSamples) noexcept
{
    if (samples == nullptr || numSamples <= 0)
        return;

    for (int i = 0; i < numSamples; ++i)
        samples[i] = static_cast<float> (tick (c, s, static_cast<double> (samples[i])));
}

inline void reset (SvfState& s) noexcept
{
    s.ic1eq = 0.0;
    s.ic2eq = 0.0;
}

// Holds one band's parameters and keeps its coefficients up to date. No filter state lives
// here: SvfState stays with the caller, one per channel.
// - Ranges: frequency [5 Hz, 0.49*sampleRate], Q [0.1, 18], gain +-48 dB. A finite value
//   outside a range is clamped to its edge.
// - A non-finite argument (NaN, +-inf) keeps the previous value, so a bad host value can
//   never reach the recursive filter state. A sampleRate <= 0 is ignored the same way.
// - The setters in any order give bit-identical coefficients to one setup() call. tan() runs
//   only when the frequency or sample rate changes; gain, Q and type reuse the cached value.
class SvfDesign
{
public:
    SvfDesign() noexcept;

    void setup (FilterType type, double sampleRate, double freqHz, double q, double gainDb) noexcept;
    void setType (FilterType type) noexcept;
    void setFrequency (double hz) noexcept;
    void setQ (double q) noexcept;
    void setGainDb (double db) noexcept;

    const SvfCoeffs& coeffs() const noexcept { return coeffs_; }
    FilterType type() const noexcept { return type_; }
    double sampleRate() const noexcept { return sampleRate_; }
    double freqHz() const noexcept { return freqHz_; }
    double q() const noexcept { return q_; }
    double gainDb() const noexcept { return gainDb_; }

private:
    FilterType type_ { FilterType::Bell };
    double sampleRate_ { 48000.0 };
    double freqHz_ { 1000.0 };
    double q_ { 0.7071 };
    double gainDb_ { 0.0 };
    double prewarp_ { 0.0 }; // cached tan(pi * freqHz_ / sampleRate_)
    SvfCoeffs coeffs_;

    void refresh (bool recomputePrewarp) noexcept;
};

} // namespace sdeq::dsp
