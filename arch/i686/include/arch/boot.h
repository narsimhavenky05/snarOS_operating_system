#ifndef SNAROS_ARCH_BOOT_H
#define SNAROS_ARCH_BOOT_H
#include <arch/memory.h>
#include "boot_info.h"

#define BOOT_MAP_ADDRESS ARCH_BOOT_MAP_ADDRESS
_Static_assert(sizeof(boot_memory_map) <= ARCH_BOOT_MAP_END - ARCH_BOOT_MAP_ADDRESS,
               "boot handoff exceeds reserved page");

/* The PMM validates magic/count before reading any ranges. BIOS stage 2
   populated the reserved page before kernel entry. Borrowed for init. */
static inline const boot_memory_map *arch_boot_memory_map(void)
{
    return (const boot_memory_map *)(arch_ptr_t)ARCH_BOOT_MAP_ADDRESS;
}
#endif
