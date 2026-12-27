#ifndef SNAROS_HEAP64_H
#define SNAROS_HEAP64_H
#include <stddef.h>
#include <stdint.h>

#define HEAP64_ALIGN 16u
#define HEAP64_PAGE 4096u
#define HEAP64_CAPACITY (16u*1024u*1024u)
#define HEAP64_BASE UINT64_C(0xffffa00000000000)
/* Grow commits a contiguous suffix atomically, or leaves it inaccessible.
   Core is serialized by its caller; no allocations in IRQ handlers. */
typedef int (*heap64_grow_fn)(void *,size_t,size_t);
struct heap64 {
    unsigned char *base;
    size_t capacity,committed;
    heap64_grow_fn grow;
    void *ctx;
};
struct heap64_stats { size_t committed,live_blocks,live_bytes,free_bytes,largest_free; };
int heap64_init(struct heap64 *,void *,size_t,heap64_grow_fn,void *);
int heap64_check(const struct heap64 *,struct heap64_stats *);
void *heap64_alloc(struct heap64 *,size_t);
int heap64_free(struct heap64 *,void *);
void *heap64_calloc(struct heap64 *,size_t,size_t);
void *heap64_realloc(struct heap64 *,void *,size_t);
int heap64_boot_init(void);
int heap64_boot_self_test(void);
/* Live wrappers serialize on one BSP and restore caller IF. No ISR allocation. */
void *kmalloc(size_t);
void kfree(void *);
void *kcalloc(size_t,size_t);
void *krealloc(void *,size_t);
#endif
