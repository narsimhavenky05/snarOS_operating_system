#define _GNU_SOURCE
#define SNAROS_TEST
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "../../kernel/pmm.c"
#include "../../arch/i686/vmm.c"

#include "vmm-mock.h"

int main(void)
{
    static const boot_memory_map test_map = {
        .magic = BOOT_MAP_MAGIC, .count = 2,
        .ranges = {{0, 0x100000, 1, 1}, {0x100000, 0x10000, 1, 1}}
    };
    unsigned int pa;
    assert(pmm_initialize(&test_map) && pmm_total_frames() == 16);
    assert(!vmm_alloc_page() && !vmm_translate(0x10000, &pa));
    assert(vmm_initialize() && !vmm_initialize());
    assert(!vmm_translate(0, &pa));
    assert(!vmm_translate(0x100000, &pa)); /* No general physical alias. */
    assert(vmm_translate(0x10001, &pa) && pa == 0x10001);
    assert(!(*entry_for(0x10000) & WRITABLE));
    assert(*entry_for(0x14000) & WRITABLE);
    assert(*entry_for(0x8000) & WRITABLE);
    assert(vmm_translate(0x5000, &pa) && !(*entry_for(0x5000) & WRITABLE));
    assert(vmm_translate(0xB8000, &pa) && (*entry_for(0xB8000) & WRITABLE));
    assert(!vmm_translate(0x90000, &pa));
    assert(!vmm_translate(VMM_LIMIT, &pa));
    assert(!vmm_translate(VMM_BASE, NULL));
    for (unsigned int t = 0; t < ARENA_TABLES; ++t)
        assert((directory[(VMM_BASE >> 22)+t] & 7u) == 3u);
    assert(vmm_self_test() && pmm_free_frames() == 16);
    assert(invalidations >= 8 && vmm_allocated_pages() == 0);
    for (unsigned int i = 0; i < 16; ++i) {
        assert(vmm_alloc_page() == VMM_BASE + i * 4096);
        assert(vmm_translate(VMM_BASE + i * 4096 + 4095, &pa) &&
               (pa & 4095u) == 4095u);
    }
    assert(!vmm_alloc_page() && !vmm_alloc_page_at(VMM_GENERAL_LIMIT - 4096, 0));
    assert(!vmm_free_page(VMM_BASE + 1) && !vmm_protect_page(VMM_LIMIT, 1));
    assert(!vmm_protect_page(0x10000, 1));
    assert(vmm_free_page(VMM_BASE + 4096));
    assert(vmm_alloc_page_at(VMM_GENERAL_LIMIT - 4096, 0));
    assert(!(*entry_for(VMM_GENERAL_LIMIT - 4096) & WRITABLE));
    assert(vmm_free_page(VMM_GENERAL_LIMIT - 4096));
    assert(vmm_alloc_page() == VMM_BASE + 4096);
    for (unsigned int i = 0; i < 16; ++i)
        assert(vmm_free_page(VMM_BASE + i * 4096));
    assert(pmm_free_frames() == 16 && !vmm_allocated_pages());
    assert(!vmm_free_page(VMM_BASE));
    static const boot_memory_map large_map = {
        .magic = BOOT_MAP_MAGIC, .count = 1,
        .ranges = {{0x100000, (VMM_GENERAL_CAPACITY + 1ull) * 4096, 1, 1}}
    };
    assert(pmm_initialize(&large_map));
    for (unsigned int i = 0; i < VMM_GENERAL_CAPACITY; ++i)
        assert(vmm_alloc_page() == VMM_BASE + i * 4096);
    assert(vmm_allocated_pages() == VMM_GENERAL_CAPACITY && pmm_free_frames() == 1);
    assert(!vmm_alloc_page()); /* Virtual arena exhausted before PMM. */
    for (unsigned int i = 0; i < VMM_GENERAL_CAPACITY; ++i)
        assert(vmm_free_page(VMM_BASE + i * 4096));
    assert(!vmm_allocated_pages() && pmm_free_frames() == VMM_GENERAL_CAPACITY + 1);
    assert(!vmm_alloc_page_at(VMM_HEAP_BASE, 1));
    assert(!vmm_heap_map_page(VMM_BASE) && !vmm_heap_unmap_page(VMM_BASE));
    assert(vmm_heap_map_page(VMM_HEAP_BASE));
    assert(!vmm_heap_map_page(VMM_HEAP_BASE));
    assert(!vmm_free_page(VMM_HEAP_BASE) && !vmm_protect_page(VMM_HEAP_BASE, 0));
    assert(vmm_translate(VMM_HEAP_BASE + 15, &pa) && (pa & 4095u) == 15);
    assert(vmm_heap_unmap_page(VMM_HEAP_BASE) && !vmm_heap_unmap_page(VMM_HEAP_BASE));
    assert(pmm_free_frames() == VMM_GENERAL_CAPACITY + 1 && !vmm_allocated_pages());
    assert(vmm_stack_available());
    unsigned int guard = VMM_STACK_BASE, stack = guard + VMM_PAGE_SIZE;
    assert(!vmm_stack_map_page(guard) && !vmm_alloc_page_at(stack, 1));
    assert(vmm_stack_map_page(stack) && !vmm_stack_available());
    assert(!vmm_heap_map_page(stack) && !vmm_free_page(stack) &&
           !vmm_protect_page(stack, 0) && !vmm_stack_map_page(stack));
    assert(vmm_translate(stack, &pa) && vmm_stack_unmap_page(stack));
    assert(vmm_stack_available() && !vmm_translate(stack, &pa) &&
           pmm_free_frames() == VMM_GENERAL_CAPACITY + 1);
    puts("PASS: stack region ownership and unmapped guard");
    puts("PASS: reserved heap ownership separation");
    puts("PASS: full 44 MiB general arena capacity and cleanup");
    puts("PASS: VMM identity permissions, arena mapping/translation, zeroing, protection, TLB hooks, exhaustion, reuse and frame ownership");
    return 0;
}
