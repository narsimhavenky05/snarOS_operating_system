#define _GNU_SOURCE
#define SNAROS_TEST
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "../../kernel/pmm.c"
#include "../../arch/i686/vmm.c"
#include "../../kernel/heap.c"
#include "vmm-mock.h"

static void test_stats(unsigned int live, unsigned int requested)
{
    heap_stats s;
    assert(heap_get_stats(&s));
    assert(s.live_blocks == live && s.requested_bytes == requested);
    assert(s.mapped_bytes == s.used_payload_bytes + s.free_payload_bytes +
                            s.metadata_bytes);
    assert(s.mapped_bytes % 4096 == 0);
    assert(s.requested_bytes <= s.used_payload_bytes);
    assert(s.largest_free_payload <= s.free_payload_bytes);
}

static void set_frames(unsigned int count)
{
    boot_memory_map map = {
        .magic = BOOT_MAP_MAGIC, .count = 1,
        .ranges = {{0x100000, count * 4096ull, 1, 1}}
    };
    assert(!vmm_allocated_pages() && heap_validate() && pmm_initialize(&map));
}

static unsigned int rand_state = 0xC0FFEE12;
static unsigned int random_u32(void)
{
    rand_state ^= rand_state << 13;
    rand_state ^= rand_state >> 17;
    rand_state ^= rand_state << 5;
    return rand_state;
}

int main(void)
{
    static const boot_memory_map map = {
        .magic = BOOT_MAP_MAGIC, .count = 1,
        .ranges = {{0x100000, 128u * 4096u, 1, 1}}
    };
    assert(!kmalloc(16) && !heap_validate() && !heap_initialize());
    assert(pmm_initialize(&map));
    assert(vmm_initialize() && vmm_self_test());
    assert(vmm_heap_map_page(HEAP_LIMIT - 4096));
    assert(!heap_initialize());
    assert(vmm_heap_unmap_page(HEAP_LIMIT - 4096));
    assert(heap_initialize() && !heap_initialize());
    assert(heap_self_test());
    test_stats(0, 0);
    assert(pmm_free_frames() == 128 && !vmm_allocated_pages());
    puts("PASS: boot heap self-test and complete PMM/VMM restoration");
    /* The hosted process is 64-bit, but the reference heap is bounded. */
    if (SIZE_MAX > UINT32_MAX) {
        size_t oversized = (size_t)UINT32_MAX + 1u;
        unsigned char *small = kmalloc(16);
        assert(small);
        small[0] = 0x5A;
        assert(!kmalloc(oversized) && !kcalloc(oversized, 1) &&
               !kcalloc(1, oversized) && !krealloc(small, oversized));
        assert(small[0] == 0x5A && kfree(small) && heap_trim());
        assert(pmm_free_frames() == 128 && !vmm_allocated_pages());
        puts("PASS: size_t API rejects requests above reference width without truncation");
    }


    /* Exact boundary and split/no-split behaviour. */
    unsigned char *a = kmalloc(1), *b = kmalloc(1), *c = kmalloc(1);
    assert(a && b && c && b-a == 32 && c-b == 32);
    assert(kfree(b) && kfree(a));
    unsigned char *d = kmalloc(33); /* 64 B span, exactly fits merged hole. */
    assert(d == a);
    assert(kfree(d) && kfree(c));
    test_stats(0, 0);
    heap_stats s;
    assert(heap_get_stats(&s) && s.free_blocks == 1 && s.mapped_bytes == 4096);
    /* A 16-byte remainder is too small for a new block, consume it. */
    d = kmalloc(4064);
    assert(d == a && heap_get_stats(&s) && s.free_blocks == 0);
    assert(s.used_payload_bytes == 4080 && s.requested_bytes == 4064);
    assert(kfree(d) && heap_trim());
    assert(pmm_free_frames() == 128 && !vmm_allocated_pages());
    puts("PASS: first-fit, aligned headers, exact/no-split boundaries and two-way coalescing");

    /* In-place expansion through a free successor, shrink, move and preservation. */
    a = kmalloc(47); b = kmalloc(96); c = kmalloc(64);
    assert(a && b && c);
    memset(a, 0xAB, 47);
    assert(kfree(b));
    assert(krealloc(a, 100) == a);
    for (unsigned i = 0; i < 47; ++i) assert(a[i] == 0xAB);
    assert(krealloc(a, 12) == a);
    memset(c, 0xBC, 64);
    unsigned char *m = krealloc(c, 10000);
    /* Whether c can grow in place or moves, its 64-byte prefix is preserved. */
    assert(m);
    for (unsigned i = 0; i < 64; ++i) assert(m[i] == 0xBC);
    assert(krealloc(a, 0) == NULL && !kfree(a));
    assert(kfree(m) && heap_trim());
    assert(!kcalloc(0, 1) && !kcalloc(0xFFFFFFFFu, 2) &&
           !kmalloc(0xFFFFFFFFu) && !kmalloc(HEAP_CAPACITY));
    puts("PASS: realloc in-place/move/shrink, zero-size and overflow contracts");

    /* Header corruption detection before mutating anything. */
    a = kmalloc(33); assert(a);
    heap_block *h = heap_header(heap_address(a) - HEADER_BYTES);
    unsigned int saved = h->span;
    h->span = 0xFFFFFFF0u;
    assert(!heap_validate() && !kfree(a) && !kmalloc(16));
    h->span = saved;
    assert(heap_validate() && !kfree(a + 1) && !kfree(a + 16) &&
           !kfree((void *)0x100000));
#if __UINTPTR_MAX__ > 0xFFFFFFFFu
    assert(!kfree((void *)((__UINTPTR_TYPE__)1 << 32)));
#endif
    assert(kfree(a) && !kfree(a) && heap_trim());
    puts("PASS: corrupt metadata, invalid/interior/high host addresses and double-free rejection");

    /* Fail part-way through growth with only two physical frames.
       Old allocation and byte pattern must survive, new PTEs rolled back. */
    set_frames(2);
    a = kmalloc(64); assert(a);
    memset(a, 0xEF, 64);
    assert(pmm_free_frames() == 1 && vmm_allocated_pages() == 1);
    assert(!kmalloc(8192));
    assert(pmm_free_frames() == 1 && vmm_allocated_pages() == 1);
    assert(!vmm_translate(HEAP_BASE + 4096, &(unsigned int){0}));
    assert(!krealloc(a, 8192));
    for (unsigned i = 0; i < 64; ++i) assert(a[i] == 0xEF);
    test_stats(1, 64);
    assert(kfree(a) && heap_trim());
    assert(pmm_free_frames() == 2 && !vmm_allocated_pages());
    puts("PASS: partial-growth physical exhaustion rollback and realloc failure preservation");

    /* The entire virtual heap capacity, with one extra physical frame.
       General arena must continue working while heap arena is exhausted. */
    set_frames(HEAP_CAPACITY / 4096u + 1u);
    a = kmalloc(HEAP_CAPACITY - HEADER_BYTES);
    assert(a == (void *)(__UINTPTR_TYPE__)(HEAP_BASE + HEADER_BYTES));
    a[0] = 1; a[HEAP_CAPACITY - HEADER_BYTES - 1u] = 2;
    assert(!kmalloc(1) && !heap_trim());
    assert(vmm_alloc_page() == VMM_BASE && !pmm_free_frames());
    assert(vmm_free_page(VMM_BASE));
    assert(kfree(a) && heap_trim() && !vmm_allocated_pages());
    assert(pmm_free_frames() == HEAP_CAPACITY / 4096u + 1);
    puts("PASS: complete 16 MiB heap boundary and independent general allocation");

    /* Deterministic stress with live payload integrity, splits, merges,
       allocate/free/reallocate and zeroing of recycled blocks. */
    set_frames(512);
    enum { SLOTS = 64 };
    struct slot { unsigned char *p; unsigned int n; unsigned char tag; } slots[SLOTS] = {{0}};
    for (unsigned step = 0; step < 5000; ++step) {
        unsigned i = random_u32() % SLOTS;
        struct slot *q = &slots[i];
        if (q->p) {
            for (unsigned j = 0; j < q->n; ++j) assert(q->p[j] == q->tag);
            if (random_u32() & 1u) {
                assert(kfree(q->p));
                q->p = NULL; q->n = 0;
            } else {
                unsigned n = random_u32() % 9000 + 1;
                unsigned char *p = krealloc(q->p, n);
                if (p) {
                    assert(!((__UINTPTR_TYPE__)p & 15u));
                    for (unsigned j = 0; j < (n < q->n ? n : q->n); ++j)
                        assert(p[j] == q->tag);
                    q->p = p; q->n = n; memset(p, q->tag, n);
                } else {
                    for (unsigned j = 0; j < q->n; ++j) assert(q->p[j] == q->tag);
                }
            }
        } else {
            unsigned n = random_u32() % 7000 + 1;
            unsigned char *p = kcalloc(n, 1);
            if (p) {
                assert(!((__UINTPTR_TYPE__)p & 15u));
                for (unsigned j = 0; j < n; ++j) assert(p[j] == 0);
                q->p = p; q->n = n; q->tag = (unsigned char)(i + 1);
                memset(p, q->tag, n);
            }
        }
        unsigned live = 0, total = 0;
        for (unsigned j = 0; j < SLOTS; ++j)
            if (slots[j].p) { ++live; total += slots[j].n; }
        test_stats(live, total);
    }
    for (unsigned i = 0; i < SLOTS; ++i) if (slots[i].p) {
        for (unsigned j = 0; j < slots[i].n; ++j)
            assert(slots[i].p[j] == slots[i].tag);
        assert(kfree(slots[i].p));
    }
    assert(heap_trim() && !vmm_allocated_pages() && pmm_free_frames() == 512);
    puts("PASS: 5000 deterministic stress operations with live payload checks and accounting");
    return 0;
}
