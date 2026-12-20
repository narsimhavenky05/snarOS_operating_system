#include "timer.h"
#include "io.h"

#define PIT_INPUT_HZ 1193182u
#define PIT_CHANNEL0 0x40u
#define PIT_COMMAND 0x43u
#define PIT_MODE2_LO_HI 0x34u
#define PIT_DIVISOR ((PIT_INPUT_HZ + TIMER_HZ / 2u) / TIMER_HZ)

_Static_assert(sizeof(unsigned int) == 4, "Requires 32-bit tick counter");
_Static_assert(PIT_DIVISOR >= 2u && PIT_DIVISOR <= 65535u,
               "Invalid PIT divisor");
_Static_assert(TIMER_HZ * TIMER_TICK_MS == 1000u, "Invalid tick conversion");

static volatile unsigned int tick_count;

void timer_initialize(void)
{
    tick_count = 0;
    /* Channel 0, low/high bytes, periodic rate generator, binary count. */
    io_out8(PIT_COMMAND, PIT_MODE2_LO_HI);
    io_out8(PIT_CHANNEL0, (unsigned char)PIT_DIVISOR);
    io_out8(PIT_CHANNEL0, (unsigned char)(PIT_DIVISOR >> 8));
}

void timer_irq_handler(void)
{
    ++tick_count;
    /* The common PIC dispatcher acknowledges IRQ0 after this returns. */
}

unsigned int timer_ticks(void)
{
    return tick_count;
}

unsigned int timer_ms_to_ticks(unsigned int milliseconds)
{
    return milliseconds / TIMER_TICK_MS + (milliseconds % TIMER_TICK_MS != 0u);
}

unsigned int timer_deadline_after_ms(unsigned int milliseconds)
{
    return timer_ticks() + timer_ms_to_ticks(milliseconds);
}

int timer_deadline_reached(unsigned int now, unsigned int deadline)
{
    return (now - deadline) < 0x80000000u;
}
