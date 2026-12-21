#pragma once

#include <cstddef>

// Conta le chiamate di lock (pthread_mutex_lock/trylock, pthread_rwlock_rdlock/wrlock) sul thread
// corrente mentre un ScopedLockCheck è attivo. Serve a verificare che processBlock non prenda lock.
//
// Solo Linux: le funzioni di pthread si intercettano definendole nell'eseguibile dei test
// (l'eseguibile esporta i simboli, così anche le chiamate da libstdc++ passano di qui).
// Su macOS l'intercettazione non è possibile senza una dylib a parte: supported() è false
// e count() resta 0.
namespace cs::test
{
struct ScopedLockCheck
{
    ScopedLockCheck();
    ~ScopedLockCheck();
    std::size_t count() const;
    static bool supported();
};
} // namespace cs::test
