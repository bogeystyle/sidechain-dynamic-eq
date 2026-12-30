// SidechainStatus: key probe readings, 30 a second, turned into one steady answer.

#include "plugin/SidechainStatus.h"

#include <catch2/catch_test_macros.hpp>

#include <utility>

namespace {

using sdeq::KeyState;
using sdeq::SidechainStatus;
using State = SidechainStatus::State;

constexpr double kFrame = 1.0 / 30.0;

// What the window sees while playing, for a stretch of time.
void play (SidechainStatus& status, KeyState key, double seconds, bool trackSilent = false)
{
    for (double t = 0.0; t < seconds; t += kFrame)
        status.update (key, trackSilent, true, kFrame);
}

SidechainStatus after (KeyState key)
{
    SidechainStatus status;
    play (status, key, 1.0);
    return status;
}

} // namespace

TEST_CASE ("plugin_sidechain_status: a key that differs from the track means connected, at once")
{
    SidechainStatus status;
    REQUIRE (status.state() == State::Waiting);
    status.update (KeyState::Distinct, false, true, kFrame);
    REQUIRE (status.state() == State::Connected);
}

TEST_CASE ("plugin_sidechain_status: the track's own audio, or no key at all, means not connected after 0.3 s")
{
    for (const auto key : { KeyState::IdenticalToMain, KeyState::Absent })
    {
        CAPTURE (sdeq::toString (key));
        SidechainStatus status = after (KeyState::Distinct);
        play (status, key, 0.2);
        REQUIRE (status.state() == State::Connected);
        play (status, key, 0.2);
        REQUIRE (status.state() == State::NotConnected);
        status.update (KeyState::Distinct, false, true, kFrame);
        REQUIRE (status.state() == State::Connected);
    }
}

TEST_CASE ("plugin_sidechain_status: single identical blocks never add up to not connected")
{
    SidechainStatus status;
    for (int i = 0; i < 100; ++i)
    {
        status.update (KeyState::Distinct, false, true, kFrame);
        status.update (KeyState::IdenticalToMain, false, true, kFrame);
        REQUIRE (status.state() == State::Connected);
    }
}

TEST_CASE ("plugin_sidechain_status: silence on both sides, or a stopped host, keeps the last answer")
{
    for (const auto& [key, expected] : { std::pair { KeyState::Distinct, State::Connected },
                                         std::pair { KeyState::IdenticalToMain, State::NotConnected } })
    {
        SidechainStatus status = after (key);
        play (status, KeyState::Silent, 60.0, true);
        REQUIRE (status.state() == expected);
        for (int i = 0; i < 1000; ++i)
            status.update (KeyState::IdenticalToMain, false, false, kFrame);  // the last block's reading, over and over
        REQUIRE (status.state() == expected);
    }
    SidechainStatus fresh;
    play (fresh, KeyState::Silent, 60.0, true);
    REQUIRE (fresh.state() == State::Waiting);
}

TEST_CASE ("plugin_sidechain_status: a connected key that rests while the track plays stays connected")
{
    SidechainStatus status = after (KeyState::Distinct);
    play (status, KeyState::Silent, 60.0);
    REQUIRE (status.state() == State::Connected);
}

TEST_CASE ("plugin_sidechain_status: a key never heard under a playing track is silent")
{
    REQUIRE (after (KeyState::Silent).state() == State::Silent);

    // Also after the track's own audio stops arriving: something else is routed in now.
    SidechainStatus status = after (KeyState::IdenticalToMain);
    status.update (KeyState::Silent, false, true, kFrame);
    REQUIRE (status.state() == State::NotConnected);
    play (status, KeyState::Silent, 0.5);
    REQUIRE (status.state() == State::Silent);
}
