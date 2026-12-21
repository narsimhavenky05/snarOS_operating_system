#include "vmm.h"
#include "memory_lock.h"
#include "pmm.h"

#define ENTRIES 1024u
#define ARENA_TABLES ((VMM_LIMIT - VMM_BASE) >> 22)
#define PRESENT 0x001u
#define WRITABLE 0x002u
#define ADDRESS_MASK 0xFFFFF000u
#define CR0_PE 0x00000001u
#define CR0_WP 0x00010000u
#define CR0_PG 0x80000000u

_Static_assert(sizeof(unsigned int) == 4, "32-bit paging entries required");
_Static_assert(VMM_PAGE_SIZE == PMM_PAGE_SIZE, "Page/frame size mismatch");
_Static_assert((VMM_BASE & 0x3FFFFFu) == 0 &&
               (VMM_LIMIT & 0x3FFFFFu) == 0, "Arena must use whole page tables");

/* All structures reside in reserved, identity-mapped, writable kernel BSS.
   Explicit alignment for CR3 and each PDE. The arena uses 16 fixed tables. */
static volatile unsigned int directory[ENTRIES] __attribute__((aligned(4096)));
static volatile unsigned int low_table[ENTRIES] __attribute__((aligned(4096)));
static volatile unsigned int arena_tables[ARENA_TABLES][ENTRIES]
    __attribute__((aligned(4096)));
static unsigned int ready, allocated_pages, hint;

#ifndef SNAROS_TEST
extern char __kernel_start[], __kernel_ro_end[], __kernel_end[];
#endif

static unsigned int physical_of(const volatile void *ptr)
{
    return (unsigned int)(__UINTPTR_TYPE__)ptr;
}

static volatile unsigned int *entry_for(unsigned int va)
{
    unsigned int pd = va >> 22;
    unsigned int pt = (va >> 12) & 1023u;
    if (!(directory[pd] & PRESENT)) return 0;
    if (pd == 0u) return &low_table[pt];
    if (va >= VMM_BASE && va < VMM_LIMIT)
        return &arena_tables[pd - (VMM_BASE >> 22)][pt];
    return 0;
}

static void invalidate(unsigned int va)
{
#ifdef SNAROS_TEST
    extern void vmm_test_invalidate(unsigned int, unsigned int);
    volatile unsigned int *pte = entry_for(va);
    vmm_test_invalidate(va, pte ? *pte : 0u);
#else
    __asm__ volatile ("invlpg (%0)" : : "r"((void *)(__UINTPTR_TYPE__)va) : "memory");
#endif
}

static int enable_cpu(void)
{
#ifdef SNAROS_TEST
    extern int vmm_test_enable(unsigned int);
    return vmm_test_enable(physical_of(directory));
#else
    unsigned int cr0, cr3, cr4;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    if (!(cr0 & CR0_PE) || (cr0 & CR0_PG)) return 0;
    /* Non-PAE, 4 KiB pages; no global mappings. */
    __asm__ volatile ("mov %%cr4, %0" : "=r"(cr4));
    cr4 &= ~(0x10u | 0x20u | 0x80u);
    __asm__ volatile ("mov %0, %%cr4" : : "r"(cr4) : "memory");
    cr3 = physical_of(directory);
    __asm__ volatile ("mov %0, %%cr3" : : "r"(cr3) : "memory");
    cr0 |= CR0_PG | CR0_WP;
    __asm__ volatile ("mov %0, %%cr0" : : "r"(cr0) : "memory");
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    return (cr0 & (CR0_PE | CR0_PG | CR0_WP)) ==
           (CR0_PE | CR0_PG | CR0_WP) &&
           (cr3 & ADDRESS_MASK) == physical_of(directory);
#endif
}

static void identity_range(unsigned int start, unsigned int end,
                           unsigned int flags)
{
    /* All callers provide aligned starts within the low 4 MiB table. */
    for (unsigned int address = start; address < end; address += VMM_PAGE_SIZE)
        low_table[address >> 12] = address | PRESENT | flags;
}

static int in_arena(unsigned int va)
{
    return va >= VMM_BASE && va < VMM_LIMIT &&
           !(va & (VMM_PAGE_SIZE - 1u));
}

int vmm_initialize(void)
{
    if (ready) return 0; /* Never clear live page tables. */
#ifdef SNAROS_TEST
    unsigned int kernel_start = 0x10000u, ro_end = 0x14000u, end = 0x70000u;
#else
    unsigned int kernel_start = physical_of(__kernel_start);
    unsigned int ro_end = physical_of(__kernel_ro_end);
    unsigned int end = physical_of(__kernel_end);
    if (physical_of(directory) < ro_end ||
        physical_of(directory) + sizeof directory > end ||
        physical_of(low_table) < ro_end ||
        physical_of(low_table) + sizeof low_table > end ||
        physical_of(arena_tables) < ro_end ||
        physical_of(arena_tables) + sizeof arena_tables > end)
        return 0;
#endif
    if (kernel_start != 0x10000u || ro_end <= kernel_start || end < ro_end ||
        end > 0x80000u || (ro_end & 4095u) ||
        (physical_of(directory) & 4095u) ||
        (physical_of(low_table) & 4095u) ||
        (physical_of(arena_tables) & 4095u))
        return 0;

    for (unsigned int i = 0; i < ENTRIES; ++i) {
        directory[i] = 0;
        low_table[i] = 0;
    }
    for (unsigned int t = 0; t < ARENA_TABLES; ++t)
        for (unsigned int i = 0; i < ENTRIES; ++i) arena_tables[t][i] = 0;

    directory[0] = physical_of(low_table) | PRESENT | WRITABLE;
    /* Page zero and unused physical address space are deliberately unmapped. */
    identity_range(0x5000u, 0x6000u, 0);             /* E820 handoff */
    identity_range(0x8000u, 0x9000u, WRITABLE);      /* Live stage 2 GDT */
    identity_range(kernel_start, ro_end, 0);          /* Text + rodata */
    identity_range(ro_end, end, WRITABLE);            /* Data, BSS, IDT, tables */
    identity_range(0x80000u, 0x90000u, WRITABLE);     /* Kernel stack */
    identity_range(0xB8000u, 0xB9000u, WRITABLE);     /* VGA text screen */
    for (unsigned int t = 0; t < ARENA_TABLES; ++t)
        directory[(VMM_BASE >> 22) + t] =
            physical_of(arena_tables[t]) | PRESENT | WRITABLE;

    allocated_pages = 0;
    hint = VMM_BASE;
    ready = (unsigned int)enable_cpu();
    return (int)ready;
}

int vmm_translate(unsigned int va, unsigned int *physical)
{
    if (!ready || !physical) return 0;
    volatile unsigned int *entry = entry_for(va);
    if (!entry || !(*entry & PRESENT)) return 0;
    *physical = (*entry & ADDRESS_MASK) | (va & 4095u);
    return 1;
}

static int in_general(unsigned int va)
{
    return in_arena(va) && va < VMM_GENERAL_LIMIT;
}

static int in_stack_page(unsigned int va)
{
    if (!in_arena(va) || va < VMM_STACK_BASE ||
        va >= VMM_STACK_BASE + VMM_STACK_SLOTS * VMM_STACK_SLOT_BYTES)
        return 0;
    unsigned int page = (va - VMM_STACK_BASE) / VMM_PAGE_SIZE;
    return page % VMM_STACK_SLOT_PAGES != 0;
}

static int in_heap(unsigned int va)
{
    return in_arena(va) && va >= VMM_HEAP_BASE;
}

static int vmm_protect_page_locked(unsigned int va, int writable)
{
    if (!ready || !in_general(va)) return 0;
    volatile unsigned int *entry = entry_for(va);
    if (!entry || !(*entry & PRESENT)) return 0;
    if (writable) *entry |= WRITABLE;
    else *entry &= ~WRITABLE;
    invalidate(va);
    return 1;
}

static int map_page(unsigned int va, int writable)
{
    if (!ready || !in_arena(va)) return 0;
    volatile unsigned int *entry = entry_for(va);
    if (!entry || (*entry & PRESENT)) return 0;
    unsigned int pa = pmm_alloc_frame();
    if (!pa) return 0;

    /* Zero the new backing frame THROUGH its virtual mapping. Physical
       RAM above conventional memory does not have an identity alias. */
    *entry = pa | PRESENT | WRITABLE;
    invalidate(va);
    volatile unsigned int *page = (volatile unsigned int *)(__UINTPTR_TYPE__)va;
    for (unsigned int i = 0; i < ENTRIES; ++i) page[i] = 0;
    if (!writable) {
        *entry &= ~WRITABLE;
        invalidate(va);
    }
    ++allocated_pages;
    return 1;
}

static int vmm_alloc_page_at_locked(unsigned int va, int writable)
{
    if (!in_general(va) || !map_page(va, writable)) return 0;
    if (hint == va) hint += VMM_PAGE_SIZE;
    return 1;
}

static int vmm_heap_available_locked(void)
{
    if (!ready) return 0;
    for (unsigned int va = VMM_HEAP_BASE; va < VMM_LIMIT; va += VMM_PAGE_SIZE) {
        volatile unsigned int *entry = entry_for(va);
        if (!entry || (*entry & PRESENT)) return 0;
    }
    return 1;
}

static int vmm_stack_available_locked(void)
{
    if (!ready) return 0;
    for (unsigned int va = VMM_STACK_BASE; va < VMM_STACK_LIMIT;
         va += VMM_PAGE_SIZE) {
        volatile unsigned int *entry = entry_for(va);
        if (!entry || (*entry & PRESENT)) return 0;
    }
    return 1;
}

static int vmm_stack_map_page_locked(unsigned int va)
{
    return in_stack_page(va) && map_page(va, 1);
}

static int vmm_heap_map_page_locked(unsigned int va)
{
    return in_heap(va) && map_page(va, 1);
}

static unsigned int vmm_alloc_page_locked(void)
{
    if (!ready) return 0;
    for (unsigned int va = hint; va < VMM_GENERAL_LIMIT; va += VMM_PAGE_SIZE) {
        volatile unsigned int *entry = entry_for(va);
        if (entry && !(*entry & PRESENT)) {
            if (!vmm_alloc_page_at(va, 1)) return 0;
            hint = va + VMM_PAGE_SIZE;
            return va;
        }
    }
    return 0;
}

static int unmap_page(unsigned int va)
{
    if (!ready || !in_arena(va)) return 0;
    volatile unsigned int *entry = entry_for(va);
    if (!entry || !(*entry & PRESENT)) return 0;
    unsigned int pa = *entry & ADDRESS_MASK;

    /* Never let a recycled frame remain reachable through a stale mapping. */
    *entry = 0;
    invalidate(va);
    --allocated_pages;
    return pmm_free_frame(pa);
}

static int vmm_free_page_locked(unsigned int va)
{
    if (!in_general(va) || !unmap_page(va)) return 0;
    if (va < hint) hint = va;
    return 1;
}

static int vmm_stack_unmap_page_locked(unsigned int va)
{
    return in_stack_page(va) && unmap_page(va);
}

static int vmm_heap_unmap_page_locked(unsigned int va)
{
    return in_heap(va) && unmap_page(va);
}

unsigned int vmm_allocated_pages(void) { return allocated_pages; }

int vmm_self_test(void)
{
    unsigned int pa, a, b;
    unsigned int free_before = pmm_free_frames();
    const unsigned int va = VMM_BASE, vb = VMM_BASE + 0x400000u;
    if (!ready || allocated_pages || free_before < 2u ||
        vmm_translate(0, &pa) || vmm_translate(va, &pa) ||
        !vmm_translate(0x10000u, &pa) || pa != 0x10000u ||
        (*entry_for(0x10000u) & WRITABLE) ||
        !vmm_translate(0x8FFFCu, &pa) || pa != 0x8FFFCu ||
        !vmm_translate(0xB8000u, &pa) || pa != 0xB8000u ||
        vmm_alloc_page_at(va + 1u, 1) || vmm_alloc_page_at(0x10000u, 1) ||
        vmm_free_page(0x10000u) || vmm_alloc_page_at(VMM_HEAP_BASE, 1) ||
        vmm_heap_map_page(VMM_BASE) || vmm_protect_page(VMM_HEAP_BASE, 0) ||
        !vmm_stack_available() || vmm_alloc_page_at(VMM_STACK_BASE, 1) ||
        vmm_stack_map_page(VMM_STACK_BASE) || vmm_stack_map_page(VMM_BASE) ||
        vmm_heap_map_page(VMM_STACK_BASE + VMM_PAGE_SIZE))
        return 0;

    if (vmm_alloc_page() != va || !vmm_alloc_page_at(vb, 1) ||
        vmm_alloc_page_at(va, 1) || pmm_free_frames() != free_before - 2u ||
        !vmm_translate(va, &a) || !vmm_translate(vb, &b) || a == b ||
        !vmm_translate(vb + 123u, &pa) || pa != b + 123u)
        return 0;
    volatile unsigned int *p = (volatile unsigned int *)(__UINTPTR_TYPE__)va;
    volatile unsigned int *q = (volatile unsigned int *)(__UINTPTR_TYPE__)vb;
    if (p[0] || p[1023] || q[0] || q[1023]) return 0;
    p[0] = 0x12345678u; p[1023] = 0xA55AA55Au;
    q[0] = 0x87654321u; q[1023] = 0x5AA55AA5u;
    if (p[0] != 0x12345678u || p[1023] != 0xA55AA55Au ||
        q[0] != 0x87654321u || q[1023] != 0x5AA55AA5u ||
        !vmm_protect_page(vb, 0) || (*entry_for(vb) & WRITABLE) ||
        q[0] != 0x87654321u || !vmm_protect_page(vb, 1))
        return 0;
    if (!vmm_free_page(va) || vmm_translate(va, &pa) || vmm_free_page(va) ||
        !vmm_free_page(vb) || pmm_free_frames() != free_before ||
        !vmm_alloc_page_at(va, 0) || !vmm_translate(va, &pa) || pa != a ||
        (*entry_for(va) & WRITABLE) || p[0] || p[1023])
        return 0;
    return vmm_free_page(va) && !allocated_pages &&
           pmm_free_frames() == free_before;
}

/* Public, nestable preemption-safe transactions. */
int vmm_protect_page(unsigned int va, int writable)
{
    memory_lock();
    int result = vmm_protect_page_locked(va, writable);
    memory_unlock();
    return result;
}

int vmm_alloc_page_at(unsigned int va, int writable)
{
    memory_lock();
    int result = vmm_alloc_page_at_locked(va, writable);
    memory_unlock();
    return result;
}

int vmm_heap_available(void)
{
    memory_lock();
    int result = vmm_heap_available_locked();
    memory_unlock();
    return result;
}

int vmm_stack_available(void)
{
    memory_lock();
    int result = vmm_stack_available_locked();
    memory_unlock();
    return result;
}

int vmm_stack_map_page(unsigned int va)
{
    memory_lock();
    int result = vmm_stack_map_page_locked(va);
    memory_unlock();
    return result;
}

int vmm_heap_map_page(unsigned int va)
{
    memory_lock();
    int result = vmm_heap_map_page_locked(va);
    memory_unlock();
    return result;
}

unsigned int vmm_alloc_page(void)
{
    memory_lock();
    unsigned int result = vmm_alloc_page_locked();
    memory_unlock();
    return result;
}

int vmm_free_page(unsigned int va)
{
    memory_lock();
    int result = vmm_free_page_locked(va);
    memory_unlock();
    return result;
}

int vmm_stack_unmap_page(unsigned int va)
{
    memory_lock();
    int result = vmm_stack_unmap_page_locked(va);
    memory_unlock();
    return result;
}

int vmm_heap_unmap_page(unsigned int va)
{
    memory_lock();
    int result = vmm_heap_unmap_page_locked(va);
    memory_unlock();
    return result;
}
