#include "LockCounter.h"

#if defined(__linux__)
  #ifndef _GNU_SOURCE
    #define _GNU_SOURCE
  #endif
  #include <atomic>
  #include <dlfcn.h>
  #include <pthread.h>

namespace
{
thread_local bool g_counting = false;
thread_local std::size_t g_count = 0;

template <typename Fn>
Fn real(std::atomic<Fn>& slot, const char* name) noexcept
{
    // Nessuno static locale: la guardia di inizializzazione potrebbe a sua volta prendere un lock.
    Fn f = slot.load(std::memory_order_acquire);
    if (f == nullptr)
    {
        f = reinterpret_cast<Fn>(dlsym(RTLD_NEXT, name));
        slot.store(f, std::memory_order_release);
    }
    return f;
}

void note() noexcept
{
    if (g_counting)
        ++g_count;
}

using MutexFn = int (*)(pthread_mutex_t*);
using RwFn = int (*)(pthread_rwlock_t*);
std::atomic<MutexFn> g_lock { nullptr }, g_trylock { nullptr };
std::atomic<RwFn> g_rdlock { nullptr }, g_wrlock { nullptr };
} // namespace

extern "C" int pthread_mutex_lock(pthread_mutex_t* m)
{
    note();
    return real(g_lock, "pthread_mutex_lock")(m);
}
extern "C" int pthread_mutex_trylock(pthread_mutex_t* m)
{
    note();
    return real(g_trylock, "pthread_mutex_trylock")(m);
}
extern "C" int pthread_rwlock_rdlock(pthread_rwlock_t* l)
{
    note();
    return real(g_rdlock, "pthread_rwlock_rdlock")(l);
}
extern "C" int pthread_rwlock_wrlock(pthread_rwlock_t* l)
{
    note();
    return real(g_wrlock, "pthread_rwlock_wrlock")(l);
}

namespace cs::test
{
ScopedLockCheck::ScopedLockCheck()
{
    g_count = 0;
    g_counting = true;
}
ScopedLockCheck::~ScopedLockCheck() { g_counting = false; }
std::size_t ScopedLockCheck::count() const { return g_count; }
bool ScopedLockCheck::supported() { return true; }
} // namespace cs::test

#else

namespace cs::test
{
ScopedLockCheck::ScopedLockCheck() = default;
ScopedLockCheck::~ScopedLockCheck() = default;
std::size_t ScopedLockCheck::count() const { return 0; }
bool ScopedLockCheck::supported() { return false; }
} // namespace cs::test

#endif
