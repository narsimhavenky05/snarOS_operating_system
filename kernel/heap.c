#include "heap.h"
#include "memory_lock.h"
#include "pmm.h"

#define U32_MAX 0xFFFFFFFFu
#define HEADER_BYTES 16u
#define MIN_SPAN (HEADER_BYTES + HEAP_ALIGNMENT)
#define TAG_COOKIE 0xA110CA7Eu

/* Implicit physically ordered list of VIRTUAL blocks, no external metadata.
   span includes header + aligned payload, prev_span describes predecessor.
   requested==0 means free; no zero-sized live allocations. Tag detects
   common accidental header corruption (not a security boundary). */
typedef struct {
    unsigned int span, prev_span, requested, tag;
} heap_block;

_Static_assert(sizeof(unsigned int) == 4 && sizeof(heap_block) == HEADER_BYTES,
               "Heap requires 32-bit words and a 16-byte header");
_Static_assert((HEAP_BASE % VMM_PAGE_SIZE) == 0 &&
               (HEAP_LIMIT % VMM_PAGE_SIZE) == 0 &&
               VMM_PAGE_SIZE % HEAP_ALIGNMENT == 0,
               "Heap region and page size must satisfy alignment");

static virt_addr_t heap_end;
static unsigned int heap_ready, heap_poisoned;

static heap_block *heap_header(virt_addr_t address)
{
    return (heap_block *)(arch_ptr_t)address;
}

static virt_addr_t heap_address(const void *ptr)
{
    return (virt_addr_t)(arch_ptr_t)ptr;
}

static unsigned int heap_tag(virt_addr_t a, const heap_block *b)
{
    return TAG_COOKIE ^ a ^ b->span ^ (b->prev_span * 33u) ^
           (b->requested * 65599u);
}

static void heap_write(virt_addr_t a, unsigned int span, unsigned int prev,
                       unsigned int requested)
{
    heap_block *b = heap_header(a);
    b->span = span;
    b->prev_span = prev;
    b->requested = requested;
    b->tag = heap_tag(a, b);
}

static void heap_fix_successor(virt_addr_t a)
{
    heap_block *b = heap_header(a);
    unsigned int next = a + b->span;
    if (next < heap_end) {
        heap_block *n = heap_header(next);
        n->prev_span = b->span;
        n->tag = heap_tag(next, n);
    }
}

/* Only traverse validated mapped addresses. Never follow a supplied pointer
   or corrupt span unchecked. Stats are derived from the same validated walk. */
static int heap_scan(heap_stats *out, unsigned int *last)
{
    if (!heap_ready || heap_poisoned || heap_end < HEAP_BASE ||
        heap_end > HEAP_LIMIT || (heap_end & (VMM_PAGE_SIZE - 1u))) return 0;

    heap_stats s = {0};
    s.mapped_bytes = heap_end - HEAP_BASE;
    unsigned int a = HEAP_BASE, prev = 0, tail = 0;
    int previous_free = 0;
    while (a < heap_end) {
        if (heap_end - a < MIN_SPAN) return 0;
        const heap_block *b = heap_header(a);
        unsigned int span = b->span, req = b->requested;
        if (span < MIN_SPAN || (span & (HEAP_ALIGNMENT - 1u)) ||
            span > heap_end - a || b->prev_span != prev ||
            req > span - HEADER_BYTES || b->tag != heap_tag(a, b))
            return 0;
        unsigned int payload = span - HEADER_BYTES;
        if (req) {
            ++s.live_blocks;
            s.requested_bytes += req;
            s.used_payload_bytes += payload;
        } else {
            if (previous_free) return 0; /* Coalescing invariant. */
            ++s.free_blocks;
            s.free_payload_bytes += payload;
            if (payload > s.largest_free_payload) s.largest_free_payload = payload;
        }
        previous_free = !req;
        s.metadata_bytes += HEADER_BYTES;
        tail = a;
        prev = span;
        a += span;
    }
    if (s.used_payload_bytes + s.free_payload_bytes + s.metadata_bytes !=
        s.mapped_bytes) return 0;
    if (out) *out = s;
    if (last) *last = tail;
    return 1;
}

int heap_initialize(void)
{
    if (heap_ready || !vmm_heap_available()) return 0;
    heap_end = HEAP_BASE;
    heap_poisoned = 0;
    heap_ready = 1;
    return 1;
}

static int heap_validate_locked(void) { return heap_scan(0, 0); }
static int heap_get_stats_locked(heap_stats *out) { return out && heap_scan(out, 0); }

/* Return total span or zero; check before addition/rounding. */
static unsigned int heap_span_for(unsigned int size)
{
    if (!size || size > U32_MAX - (HEAP_ALIGNMENT - 1u) - HEADER_BYTES)
        return 0;
    unsigned int span = ((size + HEAP_ALIGNMENT - 1u) &
                         ~(HEAP_ALIGNMENT - 1u)) + HEADER_BYTES;
    return span <= HEAP_CAPACITY ? span : 0;
}

/* Reserve and map all extra pages BEFORE touching any existing block.
   Rollback newly mapped pages on a mid-growth allocation failure. */
static int heap_grow(unsigned int need, unsigned int tail)
{
    unsigned int available = 0, prev_span = 0;
    if (tail) {
        heap_block *last = heap_header(tail);
        prev_span = last->span;
        if (!last->requested) available = last->span;
    }
    if (need <= available) return 1;
    unsigned int missing = need - available;
    if (missing > HEAP_LIMIT - heap_end) return 0;
    unsigned int bytes = (missing + VMM_PAGE_SIZE - 1u) &
                         ~(VMM_PAGE_SIZE - 1u);
    if (bytes > HEAP_LIMIT - heap_end) return 0;
    unsigned int old = heap_end, mapped = old, end = old + bytes;
    while (mapped < end) {
        if (!vmm_heap_map_page(mapped)) {
            while (mapped != old) {
                mapped -= VMM_PAGE_SIZE;
                if (!vmm_heap_unmap_page(mapped)) heap_poisoned = 1;
            }
            return 0;
        }
        mapped += VMM_PAGE_SIZE;
    }
    heap_end = end;
    if (available) {
        heap_block *last = heap_header(tail);
        heap_write(tail, available + bytes, last->prev_span, 0);
    } else {
        heap_write(old, bytes, prev_span, 0);
    }
    return 1;
}

/* Write an allocated block spanning 'need', possibly split a remainder.
   Available span may include a directly adjacent free block. If shrinking,
   include an adjacent free successor to avoid creating adjacent free blocks. */
static void heap_place(unsigned int a, unsigned int available,
                       unsigned int need, unsigned int requested)
{
    unsigned int prev = heap_header(a)->prev_span;
    if (available - need >= MIN_SPAN) {
        heap_write(a, need, prev, requested);
        heap_write(a + need, available - need, need, 0);
        heap_fix_successor(a + need);
    } else {
        heap_write(a, available, prev, requested);
        heap_fix_successor(a);
    }
}

static void * kmalloc_locked(unsigned int size)
{
    unsigned int need = heap_span_for(size), tail;
    if (!need || !heap_scan(0, &tail)) return 0;
    unsigned int a = HEAP_BASE;
    while (a < heap_end) {
        heap_block *b = heap_header(a);
        if (!b->requested && b->span >= need) {
            heap_place(a, b->span, need, size);
            return (void *)(arch_ptr_t)(a + HEADER_BYTES);
        }
        a += b->span;
    }
    if (!heap_grow(need, tail)) return 0;
    /* Free tail grew, or a new block starts at old heap_end. */
    if (tail && !heap_header(tail)->requested) a = tail;
    heap_place(a, heap_header(a)->span, need, size);
    return (void *)(arch_ptr_t)(a + HEADER_BYTES);
}

/* Validate the whole chain before matching an EXACT live payload address.
   Interior/unaligned/foreign/stale pointers do not cause arbitrary reads. */
static virt_addr_t heap_find(const void *ptr)
{
    arch_ptr_t raw = (arch_ptr_t)ptr;
    if (raw < HEAP_BASE + HEADER_BYTES || raw >= heap_end ||
        (raw & (HEAP_ALIGNMENT - 1u)) || !heap_validate()) return 0;
    for (unsigned int a = HEAP_BASE; a < heap_end; a += heap_header(a)->span)
        if (a + HEADER_BYTES == raw)
            return heap_header(a)->requested ? a : 0;
    return 0;
}

static int kfree_locked(void *ptr)
{
    if (!ptr) return 1;
    unsigned int a = heap_find(ptr);
    if (!a) return 0;
    heap_block *b = heap_header(a);
    unsigned int span = b->span, prev = b->prev_span;
    unsigned int next = a + span;
    if (next < heap_end && !heap_header(next)->requested)
        span += heap_header(next)->span;
    if (prev) {
        unsigned int before = a - prev;
        heap_block *pr = heap_header(before);
        if (!pr->requested) {
            a = before;
            span += prev;
            prev = pr->prev_span;
        }
    }
    heap_write(a, span, prev, 0);
    heap_fix_successor(a);
    return 1;
}

static void * kcalloc_locked(unsigned int count, unsigned int size)
{
    if (!count || !size || count > U32_MAX / size) return 0;
    unsigned int bytes = count * size;
    unsigned char *p = kmalloc(bytes);
    if (!p) return 0;
    for (unsigned int i = 0; i < bytes; ++i) p[i] = 0;
    return p;
}

static void * krealloc_locked(void *ptr, unsigned int size)
{
    if (!ptr) return kmalloc(size);
    if (!size) { (void)kfree(ptr); return 0; }
    unsigned int need = heap_span_for(size), a = heap_find(ptr);
    if (!need || !a) return 0;
    heap_block *b = heap_header(a);
    unsigned int old_size = b->requested, available = b->span;
    unsigned int next = a + available;
    if (next < heap_end && !heap_header(next)->requested)
        available += heap_header(next)->span;
    if (available >= need) {
        heap_place(a, available, need, size);
        return ptr;
    }
    /* Moving resize: keep original ownership and bytes on allocation failure. */
    unsigned char *replacement = kmalloc(size);
    if (!replacement) return 0;
    const unsigned char *old = ptr;
    unsigned int copy = old_size < size ? old_size : size;
    for (unsigned int i = 0; i < copy; ++i) replacement[i] = old[i];
    if (!kfree(ptr)) { heap_poisoned = 1; return 0; }
    return replacement;
}

static int heap_trim_locked(void)
{
    heap_stats s;
    if (!heap_get_stats(&s) || s.live_blocks) return 0;
    /* The all-free chain is one block (or empty). Release from the top,
       and adjust the surviving header after each successful unmap. */
    while (heap_end > HEAP_BASE) {
        unsigned int new_end = heap_end - VMM_PAGE_SIZE;
        if (!vmm_heap_unmap_page(new_end)) {
            heap_poisoned = 1;
            return 0;
        }
        heap_end = new_end;
        if (heap_end != HEAP_BASE)
            heap_write(HEAP_BASE, heap_end - HEAP_BASE, 0, 0);
    }
    return 1;
}

int heap_self_test(void)
{
    heap_stats s;
    unsigned int initial_frames = pmm_free_frames();
    unsigned int initial_pages = vmm_allocated_pages();
    phys_addr_t pa;
    if (!heap_get_stats(&s) || s.mapped_bytes || !kfree(0) ||
        kmalloc(0) || kmalloc(U32_MAX) || kcalloc(U32_MAX, 2) ||
        kcalloc(0, 8) || kfree((void *)(arch_ptr_t)HEAP_BASE) ||
        vmm_alloc_page_at(HEAP_BASE, 1))
        return 0;

    unsigned char *a = kmalloc(17), *b = kmalloc(64), *c = kcalloc(3000, 3);
    if (!a || !b || !c || (heap_address(a) & 15u) ||
        (heap_address(b) & 15u) || (heap_address(c) & 15u)) return 0;
    for (unsigned int i = 0; i < 17; ++i) a[i] = (unsigned char)(i + 10);
    for (unsigned int i = 0; i < 9000; ++i) if (c[i]) return 0;
    if (!vmm_translate(heap_address(c) + 8999, &pa) ||
        vmm_free_page(HEAP_BASE) || vmm_protect_page(HEAP_BASE, 0) ||
        kfree(a + 1) || kfree(a + 16) || heap_trim() ||
        !heap_get_stats(&s) || s.live_blocks != 3u ||
        s.requested_bytes != 9081u || s.mapped_bytes < 3u * VMM_PAGE_SIZE)
        return 0;

    /* A live neighbour forces a moving resize, followed by shrink in place. */
    unsigned char *moved = krealloc(a, 5000);
    if (!moved || moved == a) return 0;
    for (unsigned int i = 0; i < 17; ++i)
        if (moved[i] != (unsigned char)(i + 10)) return 0;
    if (kfree(a) || krealloc(moved, HEAP_CAPACITY) ||
        krealloc(moved, 32) != moved || !kfree(b) || !kfree(c) ||
        !kfree(moved) || kfree(moved) || !heap_get_stats(&s) ||
        s.live_blocks || s.free_blocks != 1u ||
        s.largest_free_payload != s.mapped_bytes - HEADER_BYTES ||
        !heap_trim() || !heap_get_stats(&s) || s.mapped_bytes ||
        pmm_free_frames() != initial_frames ||
        vmm_allocated_pages() != initial_pages ||
        vmm_translate(HEAP_BASE, &pa))
        return 0;
    return 1;
}

/* Public, nestable preemption-safe transactions. */
int heap_validate(void)
{
    memory_lock();
    int result = heap_validate_locked();
    memory_unlock();
    return result;
}

int heap_get_stats(heap_stats *out)
{
    memory_lock();
    int result = heap_get_stats_locked(out);
    memory_unlock();
    return result;
}

void * kmalloc(size_t size)
{
    if (size > HEAP_CAPACITY) return 0;
    memory_lock();
    void * result = kmalloc_locked(size);
    memory_unlock();
    return result;
}

int kfree(void *ptr)
{
    memory_lock();
    int result = kfree_locked(ptr);
    memory_unlock();
    return result;
}

void * kcalloc(size_t count, size_t size)
{
    if (count > HEAP_CAPACITY || size > HEAP_CAPACITY) return 0;
    memory_lock();
    void * result = kcalloc_locked(count, size);
    memory_unlock();
    return result;
}

void * krealloc(void *ptr, size_t size)
{
    if (size > HEAP_CAPACITY) return 0;
    memory_lock();
    void * result = krealloc_locked(ptr, size);
    memory_unlock();
    return result;
}

int heap_trim(void)
{
    memory_lock();
    int result = heap_trim_locked();
    memory_unlock();
    return result;
}
