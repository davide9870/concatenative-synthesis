#include "AllocationCounter.h"

#include <cstdlib>
#include <new>

namespace
{
thread_local bool g_counting = false;
thread_local std::size_t g_count = 0;

void* countedAlloc(std::size_t size)
{
    if (g_counting)
        ++g_count;
    if (void* p = std::malloc(size == 0 ? 1 : size))
        return p;
    throw std::bad_alloc();
}
} // namespace

void* operator new(std::size_t size) { return countedAlloc(size); }
void* operator new[](std::size_t size) { return countedAlloc(size); }
void* operator new(std::size_t size, const std::nothrow_t&) noexcept
{
    if (g_counting)
        ++g_count;
    return std::malloc(size == 0 ? 1 : size);
}
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept
{
    if (g_counting)
        ++g_count;
    return std::malloc(size == 0 ? 1 : size);
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace cs::test
{
ScopedAllocationCheck::ScopedAllocationCheck()
{
    g_count = 0;
    g_counting = true;
}
ScopedAllocationCheck::~ScopedAllocationCheck() { g_counting = false; }
std::size_t ScopedAllocationCheck::count() const { return g_count; }
} // namespace cs::test
