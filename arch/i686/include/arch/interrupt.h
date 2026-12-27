#ifndef SNAROS_ARCH_INTERRUPT_H
#define SNAROS_ARCH_INTERRUPT_H
#include <arch/types.h>

/* Same privilege i686 ABI only; the x86-64 backend will define its own. */
#define ARCH_SCHEDULE_VECTOR 0x30u
#define ARCH_KERNEL_CODE_SELECTOR 0x08u
typedef struct {
    uint32_t edi, esi, ebp, esp_saved;
    uint32_t ebx, edx, ecx, eax;
    uint32_t vector, error_code;
    uint32_t eip, cs, eflags;
} interrupt_frame;
_Static_assert(sizeof(interrupt_frame) == 52, "ISR frame size mismatch");
_Static_assert(offsetof(interrupt_frame, vector) == 32, "ISR vector offset");
_Static_assert(offsetof(interrupt_frame, error_code) == 36, "ISR error offset");
_Static_assert(offsetof(interrupt_frame, eip) == 40, "ISR IP offset");
_Static_assert(offsetof(interrupt_frame, cs) == 44, "ISR CS offset");
_Static_assert(offsetof(interrupt_frame, eflags) == 48, "ISR flags offset");
#endif
