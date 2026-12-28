#pragma once

#include <atomic>

// Global operator new/delete replacement lives in alloc_counter.cpp, linked into sdeq_rt_tests only.
// Allocations are counted on this thread only while a NoAllocScope is alive.
extern std::atomic<long> gAllocCount;
extern thread_local bool gCounting;

struct NoAllocScope
{
    NoAllocScope() noexcept { gCounting = true; }
    ~NoAllocScope() { gCounting = false; }
    NoAllocScope (const NoAllocScope&) = delete;
    NoAllocScope& operator= (const NoAllocScope&) = delete;
};

inline long allocationsSince (long start) { return gAllocCount.load() - start; }
