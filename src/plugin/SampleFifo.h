#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <juce_core/juce_core.h>

#include "plugin/MonitorMix.h"

namespace sdeq {

// A mono sample feed from the audio thread to one reader. Neither side ever waits: what does not
// fit is dropped and counted, because a gap in a picture is harmless and a late audio block is not.
// Allocates only in the constructor.
class SampleFifo
{
public:
    static constexpr int kDefaultCapacity = 32767;  // about 0.7 s at 48 kHz

    explicit SampleFifo (int capacity = kDefaultCapacity)
        : fifo_ (capacity + 1),  // AbstractFifo keeps one slot free
          samples_ (static_cast<std::size_t> (capacity) + 1)
    {
    }

    // Audio thread only. Averages the channels; a non-finite result becomes 0.
    void push (const float* const* channels, int numChannels, int numSamples) noexcept
    {
        if (numChannels <= 0 || numSamples <= 0)
            return;

        int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
        fifo_.prepareToWrite (numSamples, start1, size1, start2, size2);
        const float scale = 1.0f / static_cast<float> (numChannels);
        const auto write = [&] (int start, int size, int from)
        {
            for (int i = 0; i < size; ++i)
            {
                float sum = 0.0f;
                for (int c = 0; c < numChannels; ++c)
                    sum += channels[c][from + i];
                samples_[static_cast<std::size_t> (start + i)] = detail::finiteOrZero (sum * scale);
            }
        };
        write (start1, size1, 0);
        write (start2, size2, size1);
        fifo_.finishedWrite (size1 + size2);

        if (const int lost = numSamples - size1 - size2; lost > 0)
            dropped_.fetch_add (static_cast<std::uint64_t> (lost), std::memory_order_relaxed);
    }

    // Reader only. Copies up to maxSamples, oldest first, and returns how many.
    int pull (float* destination, int maxSamples) noexcept
    {
        int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
        fifo_.prepareToRead (maxSamples, start1, size1, start2, size2);
        std::copy_n (samples_.data() + start1, size1, destination);
        std::copy_n (samples_.data() + start2, size2, destination + size1);
        fifo_.finishedRead (size1 + size2);
        return size1 + size2;
    }

    // Reader only. AbstractFifo::reset() is not safe while the audio thread may be writing.
    void discardAll() noexcept { fifo_.finishedRead (fifo_.getNumReady()); }

    int available() const noexcept { return fifo_.getNumReady(); }
    std::uint64_t dropped() const noexcept { return dropped_.load (std::memory_order_relaxed); }

private:
    juce::AbstractFifo fifo_;
    std::vector<float> samples_;
    std::atomic<std::uint64_t> dropped_ { 0 };
};

} // namespace sdeq
