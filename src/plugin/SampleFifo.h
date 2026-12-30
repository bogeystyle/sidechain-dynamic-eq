#pragma once

#include <cstdint>

namespace sdeq {

class SampleFifo
{
public:
    static constexpr int kDefaultCapacity = 32767;
    explicit SampleFifo (int = kDefaultCapacity) {}
    void push (const float* const*, int, int) noexcept {}
    int pull (float*, int) noexcept { return 0; }
    void discardAll() noexcept {}
    int available() const noexcept { return 0; }
    std::uint64_t dropped() const noexcept { return 0; }
};

} // namespace sdeq
