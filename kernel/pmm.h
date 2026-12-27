#ifndef SNAROS_PMM_H
#define SNAROS_PMM_H

#include <arch/memory.h>
#include "boot_info.h"
#define PMM_PAGE_SIZE ARCH_PAGE_SIZE

/* Single CPU, foreground only. No allocator calls inside interrupts. */
int pmm_initialize(const boot_memory_map *map);
unsigned int pmm_map_entries(void);
unsigned int pmm_total_frames(void);
unsigned int pmm_free_frames(void);

/* Physical byte address; zero means out of memory. Memory is not zeroed. */
phys_addr_t pmm_alloc_frame(void);
/* Rejects unaligned, unmanaged, reserved and already-free frames. */
int pmm_free_frame(phys_addr_t physical_address);
int pmm_self_test(void);

#endif
