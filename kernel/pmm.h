#ifndef SNAROS_PMM_H
#define SNAROS_PMM_H

#define PMM_PAGE_SIZE 4096u
#define BOOT_MAP_ADDRESS 0x5000u
#define BOOT_MAP_MAGIC 0x534D4150u
#define BOOT_MAP_MAX 128u

typedef struct __attribute__((packed)) {
    unsigned long long base;
    unsigned long long length;
    unsigned int type;
    unsigned int attributes;
} boot_memory_range;

typedef struct __attribute__((packed)) {
    unsigned int magic;
    unsigned int count;
    boot_memory_range ranges[BOOT_MAP_MAX];
} boot_memory_map;

/* Single CPU, foreground only. No allocator calls inside interrupts. */
int pmm_initialize(const boot_memory_map *map);
unsigned int pmm_map_entries(void);
unsigned int pmm_total_frames(void);
unsigned int pmm_free_frames(void);

/* Physical byte address; zero means out of memory. Memory is not zeroed. */
unsigned int pmm_alloc_frame(void);
/* Rejects unaligned, unmanaged, reserved and already-free frames. */
int pmm_free_frame(unsigned int physical_address);
int pmm_self_test(void);

#endif
