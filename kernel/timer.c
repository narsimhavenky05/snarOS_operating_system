#include "timer.h"
#include <arch/atomic.h>

_Static_assert(TIMER_HZ * TIMER_TICK_MS == 1000u, "Invalid tick conversion");

static volatile arch_tick_t tick_count;

void timer_initialize(void)
{
    arch_atomic_store32(&tick_count, 0);
    arch_timer_start_periodic();
}

void timer_irq_handler(void)
{
    arch_atomic_store32(&tick_count, arch_atomic_load32(&tick_count) + 1u);
    /* The common PIC dispatcher acknowledges IRQ0 after this returns. */
}

arch_tick_t timer_ticks(void)
{
    return arch_atomic_load32(&tick_count);
}

unsigned int timer_ms_to_ticks(unsigned int milliseconds)
{
    return milliseconds / TIMER_TICK_MS + (milliseconds % TIMER_TICK_MS != 0u);
}

arch_tick_t timer_deadline_after_ms(unsigned int milliseconds)
{
    return timer_ticks() + timer_ms_to_ticks(milliseconds);
}

int timer_deadline_reached(arch_tick_t now, arch_tick_t deadline)
{
    return (now - deadline) < 0x80000000u;
}
