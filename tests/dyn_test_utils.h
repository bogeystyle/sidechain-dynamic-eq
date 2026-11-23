#pragma once

// Independent oracles for the dynamics tests. This header includes only dsp_test_utils.h and
// never a dsp/ header, so an oracle cannot call the code it judges.

#include "dsp_test_utils.h"

namespace sdeq::test {

// Static soft-knee curve in the textbook output-level form (Giannoulis, Massberg, Reiss):
// output level y = L below the knee, L + (1/R - 1) (L - T + W/2)^2 / (2W) inside it and
// T + (L - T)/R above it. The reduction is L - y, capped at maxCutDb. A knee of 0 or less
// takes a separate hard-knee branch with no division, so L = T gives 0 and never 0/0.
// Deliberately a different arithmetic form from the library's s * (L - T + W/2)^2 / (2W).
inline double softKneeOracleDb (double levelDb, double thrDb, double ratio, double kneeDb, double maxCutDb)
{
    const double over = levelDb - thrDb;
    double outDb = levelDb;

    if (kneeDb > 0.0)
    {
        if (2.0 * over > kneeDb)
            outDb = thrDb + over / ratio;
        else if (2.0 * over >= -kneeDb)
        {
            const double x = over + kneeDb / 2.0;
            outDb = levelDb + (1.0 / ratio - 1.0) * x * x / (2.0 * kneeDb);
        }
    }
    else if (over > 0.0)
    {
        outDb = thrDb + over / ratio;
    }

    return std::min (levelDb - outDb, maxCutDb);
}

// Steady-state gain reduction a band should settle at for a sine of amplitude amp at toneHz:
// the tone level seen through an RBJ cookbook band-pass at (detHz, detQ), then the oracle
// curve with the fixed 6 dB knee.
inline double expectedGrDb (double fs, double toneHz, double amp, double detHz, double detQ,
                            double thrDb, double ratio, double maxCutDb)
{
    const Biquad bp = cookbookDesign (CookbookType::BandPass0dB, fs, detHz, detQ, 0.0);
    const double levelDb = 20.0 * std::log10 (amp) + cookbookMagnitudeDb (bp, fs, toneHz);
    return softKneeOracleDb (levelDb, thrDb, ratio, 6.0, maxCutDb);
}

// RED stub: crossingTime is not implemented yet.
inline double crossingTime (const std::vector<double>&, std::size_t, double, bool)
{
    return 0.0;
}

} // namespace sdeq::test
