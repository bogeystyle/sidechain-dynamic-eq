#include "dsp/DynamicEqEngine.h"

namespace sdeq::dsp {

void DynamicEqEngine::prepare (double sampleRate) noexcept
{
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

void DynamicEqEngine::setEnableFadeMs (double ms) noexcept
{
    for (Band& b : bands_)
        b.setEnableFadeMs (ms);
}

void DynamicEqEngine::snapEnableFades() noexcept
{
    for (Band& b : bands_)
        b.snapEnableFade();
}

void DynamicEqEngine::setTapBand (int band) noexcept
{
    tapBand_ = band >= 0 && band < kNumBands ? band : -1;
    for (int b = 0; b < kNumBands; ++b)
        bands_[static_cast<std::size_t> (b)].setMonitored (b == tapBand_);
}

void DynamicEqEngine::reset() noexcept
{
    for (Band& b : bands_)
        b.reset();
}

void DynamicEqEngine::process (float* const* main, int numMain, const float* const* key, int numKey,
                               int numSamples, float* const* grTrace, float* const* tap) noexcept
{
    if (main == nullptr || numSamples <= 0 || numMain <= 0)
        return;

    const int nm = numMain < kMaxChannels ? numMain : kMaxChannels;
    for (int c = 0; c < nm; ++c)
        if (main[c] == nullptr)
            return;

    int nk = 0;
    if (key != nullptr && numKey > 0)
    {
        nk = numKey < kMaxChannels ? numKey : kMaxChannels;
        for (int c = 0; c < nk; ++c)
            if (key[c] == nullptr)
            {
                nk = 0;
                break;
            }
    }

    for (int i = 0; i < numSamples; ++i)
    {
        std::array<double, kMaxChannels> xPre {};
        std::array<double, kMaxChannels> x {};
        std::array<double, kMaxChannels> keyFrame {};
        for (int c = 0; c < nm; ++c)
        {
            xPre[static_cast<std::size_t> (c)] = static_cast<double> (main[c][i]);
            x[static_cast<std::size_t> (c)] = xPre[static_cast<std::size_t> (c)];
        }
        for (int c = 0; c < nk; ++c)
            keyFrame[static_cast<std::size_t> (c)] = static_cast<double> (key[c][i]);

        for (int b = 0; b < kNumBands; ++b)
        {
            Band& band = bands_[static_cast<std::size_t> (b)];
            const bool haveTrace = grTrace != nullptr && grTrace[b] != nullptr;

            const bool tapped = b == tapBand_ && tap != nullptr;
            const bool active = band.active();

            double r = 0.0;
            if (active || tapped)
            {
                const double* bandKey = nullptr;
                int numBandKey = 0;
                if (! band.params().externalKey || (nk == 0 && policy_ == NoKeyPolicy::UseInternal))
                {
                    bandKey = xPre.data();
                    numBandKey = nm;
                }
                else if (nk > 0)
                {
                    bandKey = keyFrame.data();
                    numBandKey = nk;
                }

                if (active)
                    r = band.updateGain (bandKey, numBandKey);
                else
                    band.updateDetector (bandKey, numBandKey);

                if (tapped)
                    for (int c = 0; c < kMaxChannels; ++c)
                        tap[c][i] = static_cast<float> (band.detectorOutput (c < numBandKey ? c : 0));
            }

            if (! active)
            {
                if (haveTrace)
                    grTrace[b][i] = 0.0f;
                continue;
            }

            for (int c = 0; c < nm; ++c)
                x[static_cast<std::size_t> (c)] = band.processAudio (c, x[static_cast<std::size_t> (c)]);

            if (haveTrace)
                grTrace[b][i] = static_cast<float> (r);
        }

        for (int c = 0; c < nm; ++c)
            main[c][i] = static_cast<float> (x[static_cast<std::size_t> (c)]);
    }
}

} // namespace sdeq::dsp
