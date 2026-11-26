#include <catch2/catch_test_macros.hpp>

#include "plugin/MonitorMix.h"

#include <array>
#include <cmath>
#include <cstring>
#include <limits>

using sdeq::MonitorMode;

namespace {
constexpr int N = 4;
using Buf = std::array<float, N>;

const Buf kL { 1.0f, 2.0f, 3.0f, 4.0f };
const Buf kR { 10.0f, 20.0f, 30.0f, 40.0f };
const Buf kScL { 100.0f, 200.0f, 300.0f, 400.0f };
const Buf kScR { 1000.0f, 2000.0f, 3000.0f, 4000.0f };
} // namespace

TEST_CASE ("monitor mix: mode values match parameter indices")
{
    static_assert (static_cast<int> (MonitorMode::Main) == 0);
    static_assert (static_cast<int> (MonitorMode::Sidechain) == 1);
    static_assert (static_cast<int> (MonitorMode::MainPlusSidechain) == 2);
    SUCCEED();
}

TEST_CASE ("monitor mix: Main leaves main unchanged")
{
    Buf l = kL, r = kR;
    float* main[] { l.data(), r.data() };
    const float* sc[] { kScL.data(), kScR.data() };
    sdeq::applyMonitor (MonitorMode::Main, main, 2, sc, 2, N);
    CHECK (l == kL);
    CHECK (r == kR);

    sdeq::applyMonitor (MonitorMode::Main, main, 2, nullptr, 0, N);
    CHECK (l == kL);
    CHECK (r == kR);
}

TEST_CASE ("monitor mix: Sidechain replaces stereo main with stereo sidechain")
{
    Buf l = kL, r = kR;
    float* main[] { l.data(), r.data() };
    const float* sc[] { kScL.data(), kScR.data() };
    sdeq::applyMonitor (MonitorMode::Sidechain, main, 2, sc, 2, N);
    CHECK (l == kScL);
    CHECK (r == kScR);
}

TEST_CASE ("monitor mix: Main + Sidechain adds stereo sidechain to stereo main")
{
    Buf l = kL, r = kR;
    float* main[] { l.data(), r.data() };
    const float* sc[] { kScL.data(), kScR.data() };
    sdeq::applyMonitor (MonitorMode::MainPlusSidechain, main, 2, sc, 2, N);
    for (int i = 0; i < N; ++i)
    {
        CHECK (l[i] == kL[i] + kScL[i]);
        CHECK (r[i] == kR[i] + kScR[i]);
    }
}

TEST_CASE ("monitor mix: mono sidechain fans out to both main channels")
{
    const float* sc[] { kScL.data() };
    {
        Buf l = kL, r = kR;
        float* main[] { l.data(), r.data() };
        sdeq::applyMonitor (MonitorMode::Sidechain, main, 2, sc, 1, N);
        CHECK (l == kScL);
        CHECK (r == kScL);
    }
    {
        Buf l = kL, r = kR;
        float* main[] { l.data(), r.data() };
        sdeq::applyMonitor (MonitorMode::MainPlusSidechain, main, 2, sc, 1, N);
        for (int i = 0; i < N; ++i)
        {
            CHECK (l[i] == kL[i] + kScL[i]);
            CHECK (r[i] == kR[i] + kScL[i]);
        }
    }
}

TEST_CASE ("monitor mix: mono main gets the average of a stereo sidechain")
{
    const float* sc[] { kScL.data(), kScR.data() };
    {
        Buf l = kL;
        float* main[] { l.data() };
        sdeq::applyMonitor (MonitorMode::Sidechain, main, 1, sc, 2, N);
        for (int i = 0; i < N; ++i)
            CHECK (l[i] == 0.5f * (kScL[i] + kScR[i]));
    }
    {
        Buf l = kL;
        float* main[] { l.data() };
        sdeq::applyMonitor (MonitorMode::MainPlusSidechain, main, 1, sc, 2, N);
        for (int i = 0; i < N; ++i)
            CHECK (l[i] == kL[i] + 0.5f * (kScL[i] + kScR[i]));
    }
}

TEST_CASE ("monitor mix: no sidechain")
{
    for (const bool useNull : { true, false })
    {
        const float* sc[] { kScL.data() };
        const float* const* scPtr = useNull ? nullptr : sc;

        Buf l = kL, r = kR;
        float* main[] { l.data(), r.data() };
        sdeq::applyMonitor (MonitorMode::Sidechain, main, 2, scPtr, 0, N);
        CHECK (l == Buf { 0.0f, 0.0f, 0.0f, 0.0f });
        CHECK (r == Buf { 0.0f, 0.0f, 0.0f, 0.0f });

        l = kL;
        r = kR;
        sdeq::applyMonitor (MonitorMode::MainPlusSidechain, main, 2, scPtr, 0, N);
        CHECK (l == kL);
        CHECK (r == kR);
    }
    {
        // nullptr sidechain with a nonzero channel count is also "no sidechain"
        Buf l = kL;
        float* main[] { l.data() };
        sdeq::applyMonitor (MonitorMode::Sidechain, main, 1, nullptr, 2, N);
        CHECK (l == Buf { 0.0f, 0.0f, 0.0f, 0.0f });
    }
}

TEST_CASE ("monitor mix: zero samples changes nothing")
{
    Buf l = kL, r = kR;
    float* main[] { l.data(), r.data() };
    const float* sc[] { kScL.data(), kScR.data() };
    sdeq::applyMonitor (MonitorMode::Sidechain, main, 2, sc, 2, 0);
    CHECK (l == kL);
    CHECK (r == kR);
    sdeq::applyMonitor (MonitorMode::MainPlusSidechain, main, 2, sc, 2, 0);
    CHECK (l == kL);
    CHECK (r == kR);
}

TEST_CASE ("monitor mix: non-finite key samples never reach the output (IN-01)")
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    const Buf badL { nan, 5.0f, inf, -inf };
    const Buf badR { 7.0f, nan, -inf, inf };

    for (auto mode : { MonitorMode::Sidechain, MonitorMode::MainPlusSidechain })
    {
        for (int numMain : { 1, 2 })
        {
            Buf l = kL, r = kR;
            float* main[] { l.data(), r.data() };
            const float* sc[] { badL.data(), badR.data() };
            sdeq::applyMonitor (mode, main, numMain, sc, 2, N);
            for (int i = 0; i < N; ++i)
            {
                CHECK (std::isfinite (l[static_cast<size_t> (i)]));
                if (numMain == 2)
                    CHECK (std::isfinite (r[static_cast<size_t> (i)]));
            }
        }
    }

    // Finite samples are bit-identical to the plain copy / add.
    Buf l = kL, r = kR;
    float* main[] { l.data(), r.data() };
    const float* sc[] { kScL.data(), kScR.data() };
    sdeq::applyMonitor (MonitorMode::MainPlusSidechain, main, 2, sc, 2, N);
    for (size_t i = 0; i < N; ++i)
    {
        CHECK (std::memcmp (&l[i], std::array<float, 1> { kL[i] + kScL[i] }.data(), sizeof (float)) == 0);
        CHECK (std::memcmp (&r[i], std::array<float, 1> { kR[i] + kScR[i] }.data(), sizeof (float)) == 0);
    }
}
