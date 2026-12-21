#ifndef SNAROS_TASK_H
#define SNAROS_TASK_H
#include "vmm.h"
#include "interrupts.h"

#define TASK_MAX_TASKS (VMM_STACK_SLOTS + 1u)
#define TASK_STACK_BYTES (VMM_STACK_PAGES * VMM_PAGE_SIZE)
#define TASK_QUANTUM_TICKS 3u
#define TASK_SCHEDULE_VECTOR 0x30u

typedef enum {
    TASK_UNKNOWN = 0, TASK_READY, TASK_RUNNING, TASK_SLEEPING, TASK_ZOMBIE
} task_state;
typedef void (*task_entry)(void *arg);

typedef struct {
    unsigned int current_id, active, ready, sleeping, zombies, switches;
    unsigned int demo_a, demo_b, preemptions, wakeups, sleeps, idle_ticks;
    unsigned int deferred_ticks, current_ticks, total_ticks;
    int self_test_ok, runtime_test_ok;
} task_stats;

/* Single CPU, ring 0, integer only. Idle consumes one guarded worker slot.
   Lifecycle functions are foreground-only. Root owns reaping. */
int task_initialize(void);
int task_self_test(void);
int task_runtime_start(void); /* IF clear, PIT/PIC ready; before STI */
int task_runtime_self_test(void); /* IF set; real IRQ0 preemption probe */
unsigned int task_create(task_entry entry, void *arg);
int task_yield(void);
int task_sleep_ticks(unsigned int ticks); /* IF set, <= 0x7fffffff */
__attribute__((noreturn)) void task_exit(void);
int task_reap(unsigned int id);
unsigned int task_current_id(void);
task_state task_get_state(unsigned int id);
int task_get_stats(task_stats *out);
int task_validate(void);
int task_demo_start(void);
void task_run_guard_test(void);

/* Nestable foreground exclusion from scheduling; IRQs may still run.
   Never yield/sleep/exit while held. NOT an IRQ lock or SMP mutex. */
void task_preempt_disable(void);
void task_preempt_enable(void);

/* ONLY the common interrupt dispatcher calls these with IF clear.
   Return the actual saved stack frame that IRETD must consume. */
interrupt_frame *task_schedule_trap(interrupt_frame *frame);
interrupt_frame *task_schedule_tick(interrupt_frame *frame);
#endif
