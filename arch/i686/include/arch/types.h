#ifndef SNAROS_ARCH_TYPES_H
#define SNAROS_ARCH_TYPES_H
#include <stddef.h>
#include <stdint.h>

/* Chosen target address domains, not host pointer widths. The hosted
   lane deliberately uses the same 32-bit address ABI on a 64-bit host. */
typedef uint32_t phys_addr_t;
typedef uint32_t virt_addr_t;
typedef uintptr_t arch_ptr_t;
typedef uint32_t arch_irq_state_t;
typedef uint32_t arch_tick_t;

_Static_assert(sizeof(phys_addr_t) == 4 && sizeof(virt_addr_t) == 4,
               "i686 address domain must be 32-bit");
_Static_assert(sizeof(uint32_t) == 4 && sizeof(uint64_t) == 8,
               "hardware fields require exact widths");
#ifndef SNAROS_TEST
_Static_assert(sizeof(arch_ptr_t) == 4, "i686 native pointers must be 32-bit");
#endif
#endif
