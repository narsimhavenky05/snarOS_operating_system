#ifndef SNAROS_TIMER_H
#define SNAROS_TIMER_H

#define TIMER_HZ 100u
#define TIMER_TICK_MS 10u

/* Initialize with interrupts disabled and IRQ0 masked. */
void timer_initialize(void);
void timer_irq_handler(void);

/* Atomic 32-bit tick snapshot on a single i686 CPU. Wraps after ~497 days. */
unsigned int timer_ticks(void);
/* Approximate elapsed ticks; rounds a partial tick up. */
unsigned int timer_ms_to_ticks(unsigned int milliseconds);
/* Deadlines are modular; compare within half a tick-counter cycle. */
unsigned int timer_deadline_after_ms(unsigned int milliseconds);
int timer_deadline_reached(unsigned int now, unsigned int deadline);

#endif
