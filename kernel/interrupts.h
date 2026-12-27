#ifndef SNAROS_INTERRUPTS_H
#define SNAROS_INTERRUPTS_H

#include <arch/interrupt.h>

void interrupts_initialize(void);
void interrupts_enable(void);
__attribute__((noreturn)) void interrupts_panic(const char *reason);
interrupt_frame *interrupt_dispatch(interrupt_frame *frame);
void interrupts_run_configured_test(void);

#endif
