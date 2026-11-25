// Replaces the global allocation functions to count calls made while a NoAllocScope is alive.
// Limit: this sees operator new/delete only, not raw malloc (for example JUCE HeapBlock).

#include "alloc_counter.h"

#include <cstdlib>
#include <new>

std::atomic<long> gAllocCount { 0 };
thread_local bool gCounting = false;

namespace {

void note() noexcept
{
    if (gCounting)
        gAllocCount.fetch_add (1, std::memory_order_relaxed);
}

void* plain (std::size_t n) noexcept
{
    note();
    return std::malloc (n != 0 ? n : 1);
}

void* aligned (std::size_t n, std::align_val_t al) noexcept
{
    note();
    void* p = nullptr;
    const auto a = static_cast<std::size_t> (al) < sizeof (void*) ? sizeof (void*) : static_cast<std::size_t> (al);
    return posix_memalign (&p, a, n != 0 ? n : 1) == 0 ? p : nullptr;
}

} // namespace

void* operator new (std::size_t n) { if (void* p = plain (n)) return p; throw std::bad_alloc(); }
void* operator new[] (std::size_t n) { if (void* p = plain (n)) return p; throw std::bad_alloc(); }
void* operator new (std::size_t n, const std::nothrow_t&) noexcept { return plain (n); }
void* operator new[] (std::size_t n, const std::nothrow_t&) noexcept { return plain (n); }
void* operator new (std::size_t n, std::align_val_t a) { if (void* p = aligned (n, a)) return p; throw std::bad_alloc(); }
void* operator new[] (std::size_t n, std::align_val_t a) { if (void* p = aligned (n, a)) return p; throw std::bad_alloc(); }
void* operator new (std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept { return aligned (n, a); }
void* operator new[] (std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept { return aligned (n, a); }

void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
void operator delete (void* p, const std::nothrow_t&) noexcept { std::free (p); }
void operator delete[] (void* p, const std::nothrow_t&) noexcept { std::free (p); }
void operator delete (void* p, std::align_val_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::align_val_t) noexcept { std::free (p); }
void operator delete (void* p, std::size_t, std::align_val_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t, std::align_val_t) noexcept { std::free (p); }
void operator delete (void* p, std::align_val_t, const std::nothrow_t&) noexcept { std::free (p); }
void operator delete[] (void* p, std::align_val_t, const std::nothrow_t&) noexcept { std::free (p); }
