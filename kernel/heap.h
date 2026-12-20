#ifndef SNAROS_HEAP_H
#define SNAROS_HEAP_H

#include "vmm.h"

#define HEAP_ALIGNMENT 16u
#define HEAP_BASE VMM_HEAP_BASE
#define HEAP_LIMIT VMM_LIMIT
#define HEAP_CAPACITY (HEAP_LIMIT - HEAP_BASE)

/* Single-CPU foreground-only; never call from an ISR. */
typedef struct {
    unsigned int mapped_bytes;     /* Virtual bytes backed by physical frames. */
    unsigned int requested_bytes;  /* Sum of live callers' requested sizes. */
    unsigned int used_payload_bytes; /* Includes alignment slack. */
    unsigned int free_payload_bytes;
    unsigned int largest_free_payload;
    unsigned int live_blocks;
    unsigned int free_blocks;
    unsigned int metadata_bytes;
} heap_stats;

/* Lazy initialization; no mapped pages until first allocation. */
int heap_initialize(void);
int heap_validate(void);
int heap_get_stats(heap_stats *out);
int heap_self_test(void);

void *kmalloc(unsigned int size); /* NULL for zero/overflow/exhaustion/corruption. */
void *kcalloc(unsigned int count, unsigned int size);
void *krealloc(void *ptr, unsigned int size);
/* 1 on success (including NULL), 0 for invalid/stale/corrupt pointers. */
int kfree(void *ptr);
/* Release all committed pages only when there are no live allocations.
   Ordinary kfree retains pages for reuse. 1 on success; 0 while busy/error. */
int heap_trim(void);

#endif
