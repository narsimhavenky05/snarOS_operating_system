#ifndef SNAROS_PMM64_H
#define SNAROS_PMM64_H
#include <stdint.h>
#include <stddef.h>
#include "boot64.h"

#define PMM64_PAGE_SIZE UINT64_C(4096)
#define PMM64_LOW_RESERVED UINT64_C(0x100000)
#define PMM64_MAX_BYTES (UINT64_C(64)*1024*1024*1024)
#define PMM64_MAX_FRAMES (PMM64_MAX_BYTES/PMM64_PAGE_SIZE)
#define PMM64_BITMAP_WORDS (PMM64_MAX_FRAMES/64)
#define PMM64_EFI_CONVENTIONAL 7u
#define PMM64_EFI_RUNTIME (UINT64_C(1)<<63)

struct pmm64_region { uint64_t base, bytes; };
struct pmm64_stats {
    uint64_t limit_bytes;       /* Address ceiling, including holes; not installed RAM. */
    uint64_t managed_frames;    /* Unique eligible conventional frames. */
    uint64_t allocated_frames;
    uint64_t free_frames;
};
struct pmm64 {
    uint64_t *eligible, *allocated;
    uint64_t limit_frames, scan_frames, words;
    uint64_t managed_frames, allocated_frames;
    int ready;
};
/* Bootstrap CPU only, interrupts disabled or caller serialized. Source map
   and reservations must be stable and separate from the bitmap storage.
   The address ceiling is page aligned, at most 64 GiB. No RAM frame is
   accessed by this allocator; physical addresses are integer tokens.
   All state is invalidated on failed initialization. */
int pmm64_init(struct pmm64 *p,uint64_t *eligible,uint64_t *allocated,
    size_t bitmap_words,uint64_t limit_bytes,const void *map,size_t map_bytes,
    size_t stride,const struct pmm64_region *reserved,size_t reserved_count);
/* Contiguous first-fit allocation, alignment in frames (power of two).
   ceiling=0 uses the state's full ceiling; otherwise the run must end
   at/below the page-rounded-down exclusive physical ceiling.
   Failed requests leave bitmap, statistics and *out unchanged. */
int pmm64_alloc(struct pmm64 *p,uint64_t count,uint64_t alignment,
    uint64_t ceiling,uint64_t *out);
int pmm64_free(struct pmm64 *p,uint64_t address,uint64_t count);
int pmm64_is_managed(const struct pmm64 *p,uint64_t address);
int pmm64_is_allocated(const struct pmm64 *p,uint64_t address);
int pmm64_stats(const struct pmm64 *p,struct pmm64_stats *out);
int pmm64_check(const struct pmm64 *p);

/* Global boot-time allocator; no allocation or free before init succeeds. */
int pmm64_boot_init(const struct boot64 *boot);
struct pmm64 *pmm64_boot_state(void);
int pmm64_boot_self_test(void);
#endif
