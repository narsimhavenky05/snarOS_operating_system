#ifndef SNAROS_TIMER_H
#define SNAROS_TIMER_H

#include <arch/timer.h>
#include <arch/types.h>
#define TIMER_HZ ARCH_TIMER_HZ
#define TIMER_TICK_MS ARCH_TIMER_TICK_MS

/* Initialize with interrupts disabled and IRQ0 masked. */
void timer_initialize(void);
void timer_irq_handler(void);

/* Atomic 32-bit tick snapshot on a single i686 CPU. Wraps after ~497 days. */
arch_tick_t timer_ticks(void);
/* Approximate elapsed ticks; rounds a partial tick up. */
unsigned int timer_ms_to_ticks(unsigned int milliseconds);
/* Deadlines are modular; compare within half a tick-counter cycle. */
arch_tick_t timer_deadline_after_ms(unsigned int milliseconds);
int timer_deadline_reached(arch_tick_t now, arch_tick_t deadline);

#endif
