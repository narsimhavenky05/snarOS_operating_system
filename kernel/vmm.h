#ifndef SNAROS_VMM_H
#define SNAROS_VMM_H

#define VMM_PAGE_SIZE 4096u
#define VMM_BASE 0x40000000u
#define VMM_LIMIT 0x44000000u
#define VMM_CAPACITY ((VMM_LIMIT - VMM_BASE) / VMM_PAGE_SIZE)

/* Single CPU, foreground-only. Initialize once, with interrupts disabled. */
int vmm_initialize(void);
int vmm_self_test(void);

/* Allocate a zero-filled PMM frame mapped at a free virtual page.
   Returns zero on failure. The selected virtual address is page aligned. */
unsigned int vmm_alloc_page(void);
/* Allocate a zero-filled frame at an explicit arena page.
   writable=0 selects supervisor read-only, writable!=0 read/write. */
int vmm_alloc_page_at(unsigned int virtual_address, int writable);
int vmm_protect_page(unsigned int virtual_address, int writable);
/* Remove the mapping, invalidate the TLB, and release its owned PMM frame. */
int vmm_free_page(unsigned int virtual_address);
/* Translate existing mappings, including offsets within pages.
   Physical frame addresses from this API are borrowed, NOT owned by caller. */
int vmm_translate(unsigned int virtual_address, unsigned int *physical_address);
unsigned int vmm_allocated_pages(void);

#endif
