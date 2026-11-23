#include "dsp/Svf.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace sdeq::dsp {

namespace {

// Parameter ranges (D-01). The tested and UI ranges, 20 Hz to 20 kHz and +-24 dB, sit inside.
constexpr double kMinFreqHz = 5.0;
constexpr double kMaxFreqRatio = 0.49; // of the sample rate; tan(0.49 pi) is about 32, still finite
constexpr double kMinQ = 0.1;
constexpr double kMaxQ = 18.0;
constexpr double kMaxGainDb = 48.0;

// std::clamp lets NaN through, so every caller checks isfinite first. The min() keeps the
// bounds ordered (std::clamp needs lo <= hi) at absurdly low sample rates.
double clampFreq (double hz, double sampleRate) noexcept
{
    const double maxHz = kMaxFreqRatio * sampleRate;
    return std::clamp (hz, std::min (kMinFreqHz, maxHz), maxHz);
}

double clampQ (double q) noexcept { return std::clamp (q, kMinQ, kMaxQ); }

double clampGainDb (double db) noexcept { return std::clamp (db, -kMaxGainDb, kMaxGainDb); }

// t = tan(pi*fc/fs), the bilinear prewarp. The only tan in the design path.
double prewarp (double freqHz, double sampleRate) noexcept
{
    return std::tan (std::numbers::pi * freqHz / sampleRate);
}

// Design table with A = 10^(gainDb/40), so A*A = 10^(gainDb/20). Takes the cached prewarp
// t, so a gain-only change reuses exactly the arithmetic of a full design. At 0 dB, A is
// exactly 1, which makes m1 = m2 = 0 and m0 = 1 for the three gain types: unity.
SvfCoeffs designFromPrewarp (FilterType type, double t, double q, double gainDb) noexcept
{
    const double a = std::pow (10.0, gainDb / 40.0);
    SvfCoeffs c;

    switch (type)
    {
        case FilterType::Bell:
            c.g = t;
            c.k = 1.0 / (q * a);
            c.m0 = 1.0;
            c.m1 = c.k * (a * a - 1.0);
            c.m2 = 0.0;
            break;

        case FilterType::LowShelf:
            c.g = t / std::sqrt (a);
            c.k = 1.0 / q;
            c.m0 = 1.0;
            c.m1 = c.k * (a - 1.0);
            c.m2 = a * a - 1.0;
            break;

        case FilterType::HighShelf:
            c.g = t * std::sqrt (a);
            c.k = 1.0 / q;
            c.m0 = a * a;
            c.m1 = c.k * (1.0 - a) * a;
            c.m2 = 1.0 - a * a;
            break;

        case FilterType::BandPass:
            c.g = t;
            c.k = 1.0 / q;
            c.m0 = 0.0;
            c.m1 = c.k; // 0 dB peak, like the RBJ band-pass; the paper's m1 = 1 peaks at Q
            c.m2 = 0.0;
            break;
    }

    c.a1 = 1.0 / (1.0 + c.g * (c.g + c.k));
    c.a2 = c.g * c.a1;
    c.a3 = c.g * c.a2;
    return c;
}

} // namespace

SvfCoeffs makeCoeffs (FilterType type, double sampleRate, double freqHz, double q, double gainDb) noexcept
{
    const double fc = clampFreq (freqHz, sampleRate);
    return designFromPrewarp (type, prewarp (fc, sampleRate), clampQ (q), clampGainDb (gainDb));
}

SvfDesign::SvfDesign() noexcept
{
    refresh (true);
}

void SvfDesign::setup (FilterType type, double sampleRate, double freqHz, double q, double gainDb) noexcept
{
    type_ = type;

    if (std::isfinite (sampleRate) && sampleRate > 0.0)
        sampleRate_ = sampleRate;
    if (std::isfinite (freqHz))
        freqHz_ = freqHz;
    if (std::isfinite (q))
        q_ = clampQ (q);
    if (std::isfinite (gainDb))
        gainDb_ = clampGainDb (gainDb);

    // Also re-clamps a kept frequency when the sample rate dropped below it.
    freqHz_ = clampFreq (freqHz_, sampleRate_);
    refresh (true);
}

void SvfDesign::setType (FilterType type) noexcept
{
    type_ = type;
    refresh (false);
}

void SvfDesign::setFrequency (double hz) noexcept
{
    if (! std::isfinite (hz))
        return;

    freqHz_ = clampFreq (hz, sampleRate_);
    refresh (true);
}

void SvfDesign::setQ (double q) noexcept
{
    if (! std::isfinite (q))
        return;

    q_ = clampQ (q);
    refresh (false);
}

void SvfDesign::setGainDb (double db) noexcept
{
    if (! std::isfinite (db))
        return;

    const double clamped = clampGainDb (db);
    if (clamped == gainDb_)
        return;

    gainDb_ = clamped;
    refresh (false);
}

void SvfDesign::refresh (bool recomputePrewarp) noexcept
{
    if (recomputePrewarp)
        prewarp_ = prewarp (freqHz_, sampleRate_);
    coeffs_ = designFromPrewarp (type_, prewarp_, q_, gainDb_);
}

} // namespace sdeq::dsp
