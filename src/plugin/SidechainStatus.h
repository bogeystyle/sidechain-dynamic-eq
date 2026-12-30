#pragma once

#include "plugin/KeyProbe.h"

namespace sdeq {

// Turns key probe readings into a steady answer to "is a sidechain connected?". With no sidechain
// chosen, Logic sends the track's own audio as the key, so a key identical to the track counts as
// not connected. Display only: it never changes what a band listens to. Message thread only.
class SidechainStatus
{
public:
    enum class State { Waiting, Connected, NotConnected, Silent };

    // One reading. trackSilent matters only while the key is silent. hasNewBlocks = audio was
    // processed since the last call; without it the reading is old. seconds = time since then.
    void update (KeyState key, bool trackSilent, bool hasNewBlocks, double seconds) noexcept
    {
        if (! hasNewBlocks || (key == KeyState::Silent && trackSilent))
            return;  // says nothing about the routing
        if (key == KeyState::Distinct || (key == KeyState::Silent && state_ == State::Connected))
        {
            state_ = candidate_ = State::Connected;  // a connected key may rest
            return;
        }
        const auto seen = key == KeyState::Silent ? State::Silent : State::NotConnected;
        candidateSeconds_ = seen == candidate_ ? candidateSeconds_ + seconds : seconds;
        candidate_ = seen;
        if (candidateSeconds_ >= kHoldSeconds)
            state_ = seen;
    }

    State state() const noexcept { return state_; }

private:
    static constexpr double kHoldSeconds = 0.3;  // one odd block must not flip the answer

    State state_ { State::Waiting }, candidate_ { State::Waiting };
    double candidateSeconds_ { 0.0 };
};

} // namespace sdeq
