#ifndef SNAROS_ARCH_TIMER_H
#define SNAROS_ARCH_TIMER_H
#include <arch/io.h>
#define ARCH_TIMER_HZ 100u
#define ARCH_TIMER_TICK_MS 10u
#define PIT_INPUT_HZ 1193182u
#define PIT_CHANNEL0 0x40u
#define PIT_COMMAND 0x43u
#define PIT_MODE2_LO_HI 0x34u
#define PIT_DIVISOR ((PIT_INPUT_HZ + ARCH_TIMER_HZ / 2u) / ARCH_TIMER_HZ)
_Static_assert(PIT_DIVISOR >= 2u && PIT_DIVISOR <= 65535u, "Invalid PIT divisor");
static inline void arch_timer_start_periodic(void)
{
    arch_io_out8(PIT_COMMAND, PIT_MODE2_LO_HI);
    arch_io_out8(PIT_CHANNEL0, (unsigned char)PIT_DIVISOR);
    arch_io_out8(PIT_CHANNEL0, (unsigned char)(PIT_DIVISOR >> 8));
}
#endif
