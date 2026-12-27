#ifndef SNAROS_ELF64_LOAD_H
#define SNAROS_ELF64_LOAD_H
#include <stddef.h>
#include <stdint.h>
struct elf64_plan { uint64_t span, entry; };
int elf64_plan_image(const void *image, size_t length, struct elf64_plan *plan);
int elf64_copy_image(const void *image, size_t length, void *target, size_t capacity);
#endif
