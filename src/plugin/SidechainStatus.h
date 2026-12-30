#pragma once

#include "plugin/KeyProbe.h"

namespace sdeq {

class SidechainStatus
{
public:
    enum class State { Waiting, Connected, NotConnected, Silent };

    void update (KeyState, bool, bool, double) noexcept {}
    State state() const noexcept { return State::Waiting; }
};

} // namespace sdeq
