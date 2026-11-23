#include "dsp/Band.h"

// RED stub: the chain is not wired yet, updateGain reports no reduction.

namespace sdeq::dsp {

void Band::prepare (double sampleRate) noexcept { sampleRate_ = sampleRate; }
void Band::setParams (const BandParams& params) noexcept { params_ = params; }
void Band::setTuning (const DetectorTuning& tuning) noexcept { tuning_ = tuning; }
void Band::reset() noexcept {}
double Band::updateGain (const double*, int) noexcept { return 0.0; }
double Band::processAudio (int, double x) noexcept { return x; }
void Band::updateBallistics() noexcept {}

} // namespace sdeq::dsp
