#ifndef SNAROS_ARCH_ATOMIC_H
#define SNAROS_ARCH_ATOMIC_H
#include <arch/types.h>

/* Single-word relaxed snapshots. These are not general locks or a
   synchronization ordering contract. The existing PIT has ONE writer. */
_Static_assert(__atomic_always_lock_free(sizeof(uint32_t), 0), "u32 atomic unsupported");
static inline uint32_t arch_atomic_load32(const volatile uint32_t *value)
{
    return __atomic_load_n(value, __ATOMIC_RELAXED);
}
static inline void arch_atomic_store32(volatile uint32_t *value, uint32_t data)
{
    __atomic_store_n(value, data, __ATOMIC_RELAXED);
}
#endif
