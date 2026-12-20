#ifndef SNAROS_VMM_H
#define SNAROS_VMM_H

#define VMM_PAGE_SIZE 4096u
#define VMM_BASE 0x40000000u
#define VMM_LIMIT 0x44000000u
#define VMM_CAPACITY ((VMM_LIMIT - VMM_BASE) / VMM_PAGE_SIZE)
/* 48 MiB general page allocator, 16 MiB dedicated heap subarena. */
#define VMM_HEAP_BASE 0x43000000u
#define VMM_GENERAL_LIMIT VMM_HEAP_BASE
#define VMM_GENERAL_CAPACITY ((VMM_GENERAL_LIMIT - VMM_BASE) / VMM_PAGE_SIZE)

/* Single CPU, foreground-only. Initialize once, with interrupts disabled. */
int vmm_initialize(void);
int vmm_self_test(void);

/* Allocate a zero-filled PMM frame mapped at a free virtual page.
   Returns zero on failure. The selected virtual address is page aligned. */
unsigned int vmm_alloc_page(void);
/* Allocate a zero-filled frame at an explicit GENERAL arena page.
   writable=0 selects supervisor read-only, writable!=0 read/write. */
int vmm_alloc_page_at(unsigned int virtual_address, int writable);
int vmm_protect_page(unsigned int virtual_address, int writable);
/* Remove the mapping, invalidate the TLB, and release its owned PMM frame. */
int vmm_free_page(unsigned int virtual_address);
/* Translate existing mappings, including offsets within pages.
   Physical frame addresses from this API are borrowed, NOT owned by caller. */
int vmm_translate(unsigned int virtual_address, unsigned int *physical_address);
/* Dedicated heap page provider; only heap.c may call these.
   Ordinary allocation, free and protect reject the heap subarena. */
/* True only when paging is ready and every heap PTE is absent. */
int vmm_heap_available(void);
int vmm_heap_map_page(unsigned int virtual_address);
int vmm_heap_unmap_page(unsigned int virtual_address);
unsigned int vmm_allocated_pages(void); /* General + heap mappings. */

#endif
