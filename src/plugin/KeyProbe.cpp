#include "plugin/KeyProbe.h"

#include <os/log.h>

namespace sdeq {

namespace {
constexpr int kPollHz = 2;
constexpr int kTicksBetweenCounterLogs = 10 * kPollHz;
} // namespace

const char* toString (KeyState state) noexcept
{
    switch (state)
    {
        case KeyState::Absent: return "absent";
        case KeyState::Silent: return "silent";
        case KeyState::IdenticalToMain: return "identicalToMain";
        case KeyState::Distinct: return "distinct";
    }
    return "unknown";
}

std::string formatProbe (const KeyProbe::Snapshot& s)
{
    return "SDEQ key bus=" + std::to_string (s.busEnabled) + " keyCh=" + std::to_string (s.keyCh)
           + " mainCh=" + std::to_string (s.mainCh) + " state=" + toString (s.state)
           + " blocks=" + std::to_string (s.blocks) + " bypassedBlocks=" + std::to_string (s.bypassedBlocks) + " gaps=" + std::to_string (s.gaps)
           + " lastGapMs=" + std::to_string (s.lastGapMs) + " resets=" + std::to_string (s.resets);
}

KeyProbeLogger::KeyProbeLogger (std::shared_ptr<const KeyProbe> probe) : probe_ (std::move (probe))
{
    startTimerHz (kPollHz);
}

KeyProbeLogger::~KeyProbeLogger()
{
    stopTimer();
}

void KeyProbeLogger::timerCallback()
{
    const auto now = probe_->snapshot();
    ++ticksSinceLog_;
    if (now.blocks == last_.blocks)
        return;  // not playing
    const bool first = last_.blocks == 0;
    if (! first && now.sameRouting (last_) && ticksSinceLog_ < kTicksBetweenCounterLogs)
        return;
    last_ = now;
    ticksSinceLog_ = 0;
    const auto text = formatProbe (now);
    os_log (OS_LOG_DEFAULT, "%{public}s", text.c_str());
}

} // namespace sdeq
