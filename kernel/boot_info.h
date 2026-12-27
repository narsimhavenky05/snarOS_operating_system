#ifndef SNAROS_BOOT_INFO_H
#define SNAROS_BOOT_INFO_H
#include <stdint.h>
#include <stddef.h>

/* Phase 10 handoff ABI kept byte-for-byte. A future UEFI adapter will
   populate this canonical map; it is NOT a UEFI memory descriptor. */
#define BOOT_MAP_MAGIC 0x534D4150u
#define BOOT_MAP_MAX 128u
#define BOOT_MEMORY_USABLE 1u
#define BOOT_MEMORY_VALID 1u
#define BOOT_MEMORY_NONVOLATILE 2u
typedef struct __attribute__((packed)) {
    uint64_t base;
    uint64_t length;
    uint32_t type;
    uint32_t attributes;
} boot_memory_range;
typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t count;
    boot_memory_range ranges[BOOT_MAP_MAX];
} boot_memory_map;

_Static_assert(sizeof(boot_memory_range) == 24 &&
               offsetof(boot_memory_range, attributes) == 20,
               "invalid boot range wire ABI");
_Static_assert(offsetof(boot_memory_map, ranges) == 8 &&
               sizeof(boot_memory_map) == 8 + BOOT_MAP_MAX * 24,
               "invalid boot map wire ABI");
#endif
