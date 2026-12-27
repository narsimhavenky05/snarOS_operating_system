#ifndef SNAROS_BOOT64_H
#define SNAROS_BOOT64_H
#include <stdint.h>
#include <stddef.h>

#define SNAROS_BOOT64_MAGIC UINT64_C(0x534e41523634424f)
#define SNAROS_BOOT64_VERSION 2u
#define SNAROS_PAGE64 4096u
#define SNAROS_STACK_PAGES 16u
#define SNAROS_MAP_PAGES 64u
#define SNAROS_MAX_KERNEL (16u * 1024u * 1024u)

enum { BOOT64_EXITED = 1u, BOOT64_FRAMEBUFFER = 2u };
enum { BOOT64_RGBX = 0, BOOT64_BGRX = 1 };

struct boot64 {
    uint64_t magic;
    uint32_t version, size;
    uint64_t flags;
    uint64_t kernel_base, kernel_size;
    uint64_t stack_base, stack_size;
    uint64_t map_base, map_size, map_capacity, descriptor_size;
    uint32_t descriptor_version, reserved;
    uint64_t fb_base, fb_size;
    uint32_t width, height, stride, pixel_format;
    uint64_t rsdp;
};
struct boot64_descriptor {
    uint32_t type, padding;
    uint64_t physical_start, virtual_start, pages, attribute;
};
_Static_assert(sizeof(struct boot64)==136, "boot ABI");
_Static_assert(offsetof(struct boot64,map_base)==56, "map ABI");
_Static_assert(offsetof(struct boot64,fb_base)==96, "fb ABI");
_Static_assert(sizeof(struct boot64_descriptor)==40, "UEFI descriptor prefix");
#endif
