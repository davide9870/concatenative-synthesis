#pragma once

#include <cstddef>

// Conta le allocazioni sul thread corrente mentre un ScopedAllocationCheck è attivo.
// Serve a verificare che processBlock non allochi (regola real-time).
namespace cs::test
{
struct ScopedAllocationCheck
{
    ScopedAllocationCheck();
    ~ScopedAllocationCheck();
    std::size_t count() const;
};
} // namespace cs::test
