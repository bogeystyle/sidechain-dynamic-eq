#include "dsp/DynamicEqEngine.h"

namespace sdeq::dsp {

void DynamicEqEngine::prepare (double sampleRate) noexcept
{
    sampleRate_ = sampleRate;
    for (Band& b : bands_)
        b.prepare (sampleRate);
}

void DynamicEqEngine::setBandParams (int band, const BandParams& params) noexcept
{
    if (band < 0 || band >= kNumBands)
        return;
    bands_[static_cast<std::size_t> (band)].setParams (params);
}

void DynamicEqEngine::setDetectorTuning (const DetectorTuning& tuning) noexcept
{
    for (Band& b : bands_)
        b.setTuning (tuning);
}

void DynamicEqEngine::reset() noexcept
{
    for (Band& b : bands_)
        b.reset();
}

void DynamicEqEngine::process (float* const*, int, const float* const*, int, int, float* const*) noexcept
{
}

} // namespace sdeq::dsp
