#ifndef SNAROS_INTERRUPTS_H
#define SNAROS_INTERRUPTS_H

/* Same-privilege 32-bit stack frame, matching kernel/isr.asm. */
typedef struct {
    unsigned int edi, esi, ebp, esp_saved;
    unsigned int ebx, edx, ecx, eax;
    unsigned int vector, error_code;
    unsigned int eip, cs, eflags;
} interrupt_frame;

void interrupts_initialize(void);
void interrupts_enable(void);
__attribute__((noreturn)) void interrupts_panic(const char *reason);
interrupt_frame *interrupt_dispatch(interrupt_frame *frame);
void interrupts_run_configured_test(void);

#endif
