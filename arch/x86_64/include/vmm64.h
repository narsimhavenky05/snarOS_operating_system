#ifndef SNAROS_VMM64_H
#define SNAROS_VMM64_H
#include <stdint.h>
#include <stddef.h>
#include "boot64.h"
#include "cpu64.h"

#define VMM64_PAGE UINT64_C(4096)
#define VMM64_LARGE UINT64_C(0x200000)
#define VMM64_POOL_PAGES 512u
#define VMM64_RW UINT64_C(2)
#define VMM64_PWT UINT64_C(8)
#define VMM64_PCD UINT64_C(16)
#define VMM64_NX (UINT64_C(1)<<63)
#define VMM64_PERMS (VMM64_RW|VMM64_PWT|VMM64_PCD|VMM64_NX)
#define VMM64_TEST_VA UINT64_C(0xffff800000000000)
#define VMM64_FATAL_VA UINT64_C(0xffff900000100000)

/* Bootstrap-only, caller serialized. Pool is reserved, zeroed by init,
   contiguous in physical memory, and permanently accessible to the kernel.
   Core does NOT invalidate CPU caches: live callers must do so before reuse.
   No user mappings, global mappings, 1 GiB leaves, or 5-level paging. */
struct vmm64 {
    uint64_t *pool;
    uint64_t physical, mask;
    unsigned capacity, used;
    uint8_t busy[VMM64_POOL_PAGES];
};
int vmm64_init(struct vmm64 *v,uint64_t *pool,uint64_t physical,unsigned pages,unsigned physical_bits);
int vmm64_map(struct vmm64 *v,uint64_t va,uint64_t pa,uint64_t bytes,uint64_t flags);
int vmm64_unmap(struct vmm64 *v,uint64_t va,uint64_t *pa); /* 4 KiB leaves only */
int vmm64_translate(const struct vmm64 *v,uint64_t va,uint64_t *pa,uint64_t *flags,uint64_t *bytes);
int vmm64_boot_init(const struct boot64 *boot);
int vmm64_boot_self_test(void);
int vmm64_handle_fault(struct cpu64_frame *f);
__attribute__((noreturn)) void vmm64_run_fatal_test(void);
/* Narrow, subsystem-owned live mappings. Heap grows only at its committed
   suffix; Local APIC maps one reserved MMIO page, never a PMM data frame. */
int vmm64_heap_extend(size_t offset,size_t bytes);
int vmm64_heap_check(size_t committed);
int vmm64_heap_rollback_self_test(void);
#define VMM64_LAPIC_VA UINT64_C(0xffffb00000000000)
int vmm64_map_lapic(uint64_t physical);
#define VMM64_IOAPIC_VA UINT64_C(0xffffb10000000000)
#define VMM64_HPET_VA UINT64_C(0xffffb20000000000)
#define VMM64_STORAGE_VA UINT64_C(0xffffb30000000000)
#define VMM64_STORAGE_PAGES 64u
#define VMM64_TASK_VA UINT64_C(0xffffa10000000000)
#define VMM64_TASK_SLOT (5*4096u)
int vmm64_map_mmio(uint64_t va,uint64_t physical);
int vmm64_task_stack(unsigned slot,uint64_t *low,uint64_t *high);
int vmm64_task_release(unsigned slot);
int vmm64_on_kernel_root(void);
int vmm64_user_root_sync(uint64_t);
void vmm64_select_root(uint64_t);
#endif
