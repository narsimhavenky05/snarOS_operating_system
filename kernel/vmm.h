#ifndef SNAROS_VMM_H
#define SNAROS_VMM_H

#include <arch/memory.h>
#define VMM_PAGE_SIZE ARCH_PAGE_SIZE
#define VMM_BASE ARCH_VMM_BASE
#define VMM_LIMIT ARCH_VMM_LIMIT
#define VMM_CAPACITY ((VMM_LIMIT - VMM_BASE) / VMM_PAGE_SIZE)
/* 44 MiB general, 4 MiB reserved task-stack arena, 16 MiB heap. */
#define VMM_HEAP_BASE ARCH_VMM_HEAP_BASE
#define VMM_STACK_BASE ARCH_VMM_STACK_BASE
#define VMM_STACK_LIMIT VMM_HEAP_BASE
#define VMM_GENERAL_LIMIT VMM_STACK_BASE
/* Each slot: one permanently unmapped guard page + four stack pages.
   Eight worker slots currently use only 40 virtual pages of this arena. */
#define VMM_STACK_SLOTS 8u
#define VMM_STACK_PAGES 4u
#define VMM_STACK_SLOT_PAGES (VMM_STACK_PAGES + 1u)
#define VMM_STACK_SLOT_BYTES (VMM_STACK_SLOT_PAGES * VMM_PAGE_SIZE)
#define VMM_GENERAL_CAPACITY ((VMM_GENERAL_LIMIT - VMM_BASE) / VMM_PAGE_SIZE)

/* Single CPU, foreground-only. Initialize once, with interrupts disabled. */
int vmm_initialize(void);
int vmm_self_test(void);

/* Allocate a zero-filled PMM frame mapped at a free virtual page.
   Returns zero on failure. The selected virtual address is page aligned. */
virt_addr_t vmm_alloc_page(void);
/* Allocate a zero-filled frame at an explicit GENERAL arena page.
   writable=0 selects supervisor read-only, writable!=0 read/write. */
int vmm_alloc_page_at(virt_addr_t virtual_address, int writable);
int vmm_protect_page(virt_addr_t virtual_address, int writable);
/* Remove the mapping, invalidate the TLB, and release its owned PMM frame. */
int vmm_free_page(virt_addr_t virtual_address);
/* Translate existing mappings, including offsets within pages.
   Physical frame addresses from this API are borrowed, NOT owned by caller. */
int vmm_translate(virt_addr_t virtual_address, phys_addr_t *physical_address);
/* Dedicated heap page provider; only heap.c may call these.
   Ordinary allocation, free and protect reject the heap subarena. */
/* True only when paging is ready and every heap PTE is absent. */
int vmm_heap_available(void);
int vmm_heap_map_page(virt_addr_t virtual_address);
int vmm_heap_unmap_page(virt_addr_t virtual_address);
/* Dedicated stack provider, reserved for task.c. Guard pages and unused
   slot addresses cannot be mapped via any allocator. */
int vmm_stack_available(void);
int vmm_stack_map_page(virt_addr_t virtual_address);
int vmm_stack_unmap_page(virt_addr_t virtual_address);
unsigned int vmm_allocated_pages(void); /* General + stacks + heap. */

#endif
