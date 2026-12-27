#ifndef SNAROS_BOOT64_VALIDATE_H
#define SNAROS_BOOT64_VALIDATE_H
#include "boot64.h"
int boot64_framebuffer_valid(const struct boot64 *b);
int boot64_validate(const struct boot64 *b, uint64_t *conventional_pages);
#endif
