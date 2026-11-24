#pragma once

#include <cstddef>
#include <vector>

#include "dsp/Band.h"
#include "dyn_test_utils.h"

namespace sdeq::test {

// Per-sample traces of one band run.
struct BandTrace
{
    std::vector<double> gr;
    std::vector<double> level;
    std::vector<double> out;
};

// Drives a band one sample at a time: a one-channel key frame through updateGain(), then the
// main sample through processAudio() when main is non-null (out stays empty otherwise).
// Records the reduction and detector level after the key frame, and the audio output.
inline BandTrace runBand (sdeq::dsp::Band& band, const std::vector<double>& key, const std::vector<double>* main)
{
    BandTrace t;
    t.gr.reserve (key.size());
    t.level.reserve (key.size());
    if (main != nullptr)
        t.out.reserve (key.size());

    for (std::size_t i = 0; i < key.size(); ++i)
    {
        const double k = key[i];
        band.updateGain (&k, 1);
        t.gr.push_back (band.reductionDb());
        t.level.push_back (band.levelDb());
        if (main != nullptr)
            t.out.push_back (band.processAudio (0, (*main)[i]));
    }
    return t;
}

} // namespace sdeq::test
