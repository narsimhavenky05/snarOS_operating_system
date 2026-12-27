#include "pmm.h"
#include "memory_lock.h"

#define ADDRESS_LIMIT ARCH_PHYSICAL_LIMIT
#define FRAME_COUNT ((unsigned int)(ARCH_PHYSICAL_LIMIT / PMM_PAGE_SIZE))
#define FIRST_FRAME (ARCH_ALLOCATABLE_PHYS_START / PMM_PAGE_SIZE)
#define BITMAP_BYTES (FRAME_COUNT / 8u)
#define E820_USABLE BOOT_MEMORY_USABLE

_Static_assert(sizeof(unsigned int) == 4 && sizeof(unsigned long long) == 8,
               "Requires exact integer widths");
_Static_assert(sizeof(boot_memory_range) == 24, "Invalid E820 entry layout");
_Static_assert(sizeof(boot_memory_map) == 8 + BOOT_MAP_MAX * 24,
               "Invalid boot memory map layout");

/* One bitmap describes eligibility, one describes allocated ownership.
   Both reside in the kernel's reserved low-memory BSS. */
static unsigned char eligible[BITMAP_BYTES];
static unsigned char allocated[BITMAP_BYTES];
static unsigned int map_entries, total_frames, free_frames, next_hint;

static int get_bit(const unsigned char *map, unsigned int frame)
{
    return (map[frame >> 3] >> (frame & 7u)) & 1u;
}

static void set_bit(unsigned char *map, unsigned int frame, int value)
{
    unsigned char mask = (unsigned char)(1u << (frame & 7u));
    if (value) map[frame >> 3] |= mask;
    else map[frame >> 3] &= (unsigned char)~mask;
}

static int range_usable(const boot_memory_range *range)
{
    /* Reject nonvolatile ranges as normal RAM, even if marked type 1. */
    return range->type == E820_USABLE && !(range->attributes & BOOT_MEMORY_NONVOLATILE);
}

static void apply_range(const boot_memory_range *range, int make_eligible)
{
    unsigned long long start = range->base;
    unsigned long long length = range->length;
    if (!(range->attributes & BOOT_MEMORY_VALID) || !length || start >= ADDRESS_LIMIT)
        return;

    /* Clip before adding: handles ranges that extend past 4 GiB or wrap. */
    if (length > ADDRESS_LIMIT - start) length = ADDRESS_LIMIT - start;
    unsigned long long end = start + length;
    unsigned int first, last;
    if (make_eligible) {
        /* Only complete 4 KiB frames are candidates. */
        first = (unsigned int)((start + PMM_PAGE_SIZE - 1u) >> 12);
        last = (unsigned int)(end >> 12);
    } else {
        /* Any overlap with reserved memory makes the whole frame unusable. */
        first = (unsigned int)(start >> 12);
        last = (unsigned int)((end + PMM_PAGE_SIZE - 1u) >> 12);
    }
    if (first < FIRST_FRAME) first = FIRST_FRAME;
    if (last > FRAME_COUNT) last = FRAME_COUNT;
    for (unsigned int frame = first; frame < last; ++frame)
        set_bit(eligible, frame, make_eligible);
}

int pmm_initialize(const boot_memory_map *map)
{
    map_entries = total_frames = free_frames = 0;
    next_hint = FIRST_FRAME;
    for (unsigned int i = 0; i < BITMAP_BYTES; ++i) {
        eligible[i] = 0;
        allocated[i] = 0;
    }
    if (!map || map->magic != BOOT_MAP_MAGIC ||
        !map->count || map->count > BOOT_MAP_MAX)
        return 0;

    map_entries = map->count;
    /* First union all usable ranges, then subtract every reserved range.
       This remains conservative for overlaps and unsorted entries. */
    for (unsigned int i = 0; i < map_entries; ++i)
        if (range_usable(&map->ranges[i])) apply_range(&map->ranges[i], 1);
    for (unsigned int i = 0; i < map_entries; ++i)
        if (!range_usable(&map->ranges[i])) apply_range(&map->ranges[i], 0);

    for (unsigned int frame = FIRST_FRAME; frame < FRAME_COUNT; ++frame)
        if (get_bit(eligible, frame)) ++total_frames;
    free_frames = total_frames;
    return total_frames != 0;
}

unsigned int pmm_map_entries(void) { return map_entries; }
unsigned int pmm_total_frames(void) { return total_frames; }
unsigned int pmm_free_frames(void) { return free_frames; }

static phys_addr_t pmm_alloc_frame_locked(void)
{
    if (!free_frames) return 0;
    /* next_hint is a lower bound: earlier frames are unavailable/in use. */
    for (unsigned int frame = next_hint; frame < FRAME_COUNT; ++frame) {
        if (!get_bit(eligible, frame) || get_bit(allocated, frame)) continue;
        set_bit(allocated, frame, 1);
        --free_frames;
        next_hint = frame + 1u;
        return frame << 12;
    }
    return 0; /* Defensive: unreachable if counters and bitmaps agree. */
}

static int pmm_free_frame_locked(phys_addr_t physical_address)
{
    if (physical_address & (PMM_PAGE_SIZE - 1u)) return 0;
    unsigned int frame = physical_address >> 12;
    if (frame < FIRST_FRAME || !get_bit(eligible, frame) ||
        !get_bit(allocated, frame)) return 0;
    set_bit(allocated, frame, 0);
    ++free_frames;
    if (frame < next_hint) next_hint = frame;
    return 1;
}

int pmm_self_test(void)
{
    unsigned int before = pmm_free_frames();
    if (before < 2u || pmm_free_frame(0) || pmm_free_frame(ARCH_KERNEL_LOAD))
        return 0;
    phys_addr_t a = pmm_alloc_frame(), b = pmm_alloc_frame();
    if (!a || !b || a == b || (a & 4095u) || (b & 4095u) ||
        pmm_free_frames() != before - 2u || pmm_free_frame(a + 1u))
        return 0;

    /* Flat identity addressing: test real backing RAM, not only bitmaps. */
    volatile unsigned int *pa = (volatile unsigned int *)(arch_ptr_t)a;
    volatile unsigned int *pb = (volatile unsigned int *)(arch_ptr_t)b;
    unsigned int a0 = pa[0], a1 = pa[1023], b0 = pb[0], b1 = pb[1023];
    pa[0] = 0x13579BDFu; pa[1023] = 0x2468ACE0u;
    pb[0] = 0xA55AA55Au; pb[1023] = 0x5AA55AA5u;
    int valid = pa[0] == 0x13579BDFu && pa[1023] == 0x2468ACE0u &&
                pb[0] == 0xA55AA55Au && pb[1023] == 0x5AA55AA5u;
    pa[0] = a0; pa[1023] = a1; pb[0] = b0; pb[1023] = b1;

    if (!pmm_free_frame(a) || pmm_free_frame(a) || !pmm_free_frame(b))
        return 0;
    phys_addr_t again = pmm_alloc_frame();
    if (again != a || !pmm_free_frame(again)) return 0;
    return valid && pmm_free_frames() == before;
}

/* Public, nestable preemption-safe transactions. */
phys_addr_t pmm_alloc_frame(void)
{
    memory_lock();
    phys_addr_t result = pmm_alloc_frame_locked();
    memory_unlock();
    return result;
}

int pmm_free_frame(phys_addr_t physical_address)
{
    memory_lock();
    int result = pmm_free_frame_locked(physical_address);
    memory_unlock();
    return result;
}
