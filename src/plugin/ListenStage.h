#pragma once

namespace sdeq {

// What the plugin plays: its normal output, or what one band's detector hears.
enum class ListenTarget : int { Off = 0, Band1 = 1, Band2 = 2, Band3 = 3, Band4 = 4 };

inline constexpr int tapBandFor (ListenTarget) noexcept { return -1; }

class ListenStage
{
public:
    void prepare (double) noexcept {}
    void tick (ListenTarget) noexcept {}
    void snap (ListenTarget) noexcept {}
    double step() noexcept { return 1.0; }
    double gain() const noexcept { return 1.0; }
    ListenTarget source() const noexcept { return ListenTarget::Off; }
};

} // namespace sdeq
