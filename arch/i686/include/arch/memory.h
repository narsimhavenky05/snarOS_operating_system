#ifndef SNAROS_ARCH_MEMORY_H
#define SNAROS_ARCH_MEMORY_H
#include <arch/types.h>

/* Target-selected memory layout; BIOS assembly and linker still assert
   the same addresses independently. Phase 20 will introduce a new layout. */
#define ARCH_PAGE_SIZE 4096u
#define ARCH_PHYSICAL_LIMIT 0x100000000ull
#define ARCH_KERNEL_LOAD 0x10000u
#define ARCH_KERNEL_LIMIT 0x80000u
#define ARCH_ROOT_STACK_LOW 0x80000u
#define ARCH_ROOT_STACK_TOP 0x90000u
#define ARCH_BOOT_MAP_ADDRESS 0x5000u
#define ARCH_BOOT_MAP_END 0x6000u
#define ARCH_STAGE2_ADDRESS 0x8000u
#define ARCH_STAGE2_END 0x9000u
#define ARCH_VGA_ADDRESS 0xB8000u
#define ARCH_VGA_END 0xB9000u
#define ARCH_ALLOCATABLE_PHYS_START 0x100000u
#define ARCH_VMM_BASE 0x40000000u
#define ARCH_VMM_LIMIT 0x44000000u
#define ARCH_VMM_HEAP_BASE 0x43000000u
#define ARCH_VMM_STACK_BASE 0x42C00000u

/* This conversion is only for the CURRENT low identity-mapped object
   region. Never use it for arbitrary heap, stack or physical addresses. */
static inline phys_addr_t arch_low_identity_physical(const volatile void *ptr)
{
    return (phys_addr_t)(arch_ptr_t)ptr;
}
#endif
