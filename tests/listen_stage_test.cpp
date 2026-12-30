// The switch between the normal output and a listened-to signal: fade out, swap at zero, fade in.

#include <catch2/catch_test_macros.hpp>

#include "plugin/ListenStage.h"

using sdeq::ListenStage;
using sdeq::ListenTarget;

namespace {
constexpr int kTick = 16;

// One control tick: the request is read once, then every sample steps the gain.
void runTick (ListenStage& s, ListenTarget request)
{
    s.tick (request);
    for (int i = 0; i < kTick; ++i)
        s.step();
}
} // namespace

TEST_CASE ("listen stage: a switch fades out over 5 ms, swaps at zero and fades back in")
{
    ListenStage s;
    s.prepare (48000.0);  // 5 ms = 240 samples = 15 ticks
    REQUIRE (s.source() == ListenTarget::Off);
    REQUIRE (s.gain() == 1.0);

    double last = 1.0;
    for (int t = 0; t < 15; ++t)
    {
        s.tick (ListenTarget::Band2);
        REQUIRE (s.source() == ListenTarget::Off);
        for (int i = 0; i < kTick; ++i)
        {
            const double g = s.step();
            REQUIRE (g < last);
            last = g;
        }
    }
    REQUIRE (last == 0.0);

    for (int t = 0; t < 15; ++t)
    {
        s.tick (ListenTarget::Band2);
        REQUIRE (s.source() == ListenTarget::Band2);
        for (int i = 0; i < kTick; ++i)
        {
            const double g = s.step();
            REQUIRE (g > last);
            last = g;
        }
    }
    REQUIRE (last == 1.0);
    runTick (s, ListenTarget::Band2);
    REQUIRE (s.gain() == 1.0);
}

TEST_CASE ("listen stage: rapid requests end on the last one and the source only changes at zero gain")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0 })
    {
        ListenStage s;
        s.prepare (rate);
        const ListenTarget requests[] { ListenTarget::Band1, ListenTarget::Band3, ListenTarget::Off,
                                        ListenTarget::Band4, ListenTarget::Band2 };
        auto source = s.source();
        double gain = s.gain();
        const auto check = [&] (ListenTarget request)
        {
            s.tick (request);
            if (s.source() != source)
                REQUIRE (gain == 0.0);
            source = s.source();
            for (int i = 0; i < kTick; ++i)
                gain = s.step();
        };
        for (int round = 0; round < 40; ++round)
            for (const auto r : requests)
                for (int t = 0; t <= round; ++t)
                    check (r);
        for (int t = 0; t < 70; ++t)  // two full ramps at 96 kHz
            check (ListenTarget::Band2);
        REQUIRE (s.source() == ListenTarget::Band2);
        REQUIRE (s.gain() == 1.0);
    }
}

TEST_CASE ("listen stage: snap applies the request at full gain")
{
    ListenStage s;
    s.prepare (48000.0);
    runTick (s, ListenTarget::Band1);  // mid-fade
    s.snap (ListenTarget::Band4);
    REQUIRE (s.source() == ListenTarget::Band4);
    REQUIRE (s.step() == 1.0);
}

TEST_CASE ("listen stage: each target maps to its band")
{
    REQUIRE (sdeq::tapBandFor (ListenTarget::Off) == -1);
    REQUIRE (sdeq::tapBandFor (ListenTarget::Band1) == 0);
    REQUIRE (sdeq::tapBandFor (ListenTarget::Band4) == 3);
    REQUIRE (sdeq::tapBandFor (ListenTarget::Delta) == -1);
}
