#ifndef SNAROS_TASK_H
#define SNAROS_TASK_H
#include "vmm.h"
#include "interrupts.h"
#include <arch/cpu.h>

#define TASK_MAX_TASKS (VMM_STACK_SLOTS + 1u)
#define TASK_STACK_BYTES (VMM_STACK_PAGES * VMM_PAGE_SIZE)
#define TASK_QUANTUM_TICKS 3u
#define TASK_SCHEDULE_VECTOR ARCH_SCHEDULE_VECTOR
#define TASK_IF ARCH_IRQ_ENABLED_STATE /* compatibility for hosted probes */
#define TASK_WAIT_FOREVER 0xFFFFFFFFu
#define TASK_NO_OWNER 0xFFFFFFFFu

typedef enum {
    TASK_UNKNOWN = 0, TASK_READY, TASK_RUNNING, TASK_SLEEPING, TASK_ZOMBIE, TASK_BLOCKED
} task_state;
typedef void (*task_entry)(void *arg);

/* Bounded FIFO of task IDs. Initialize only before publishing / when empty.
   Storage must remain live until all waiters have been removed. */
typedef struct {
    unsigned int count;
    unsigned int ids[TASK_MAX_TASKS];
} task_wait_queue;
typedef enum {
    TASK_WAIT_INVALID = -1, TASK_WAIT_DEADLOCK = -2,
    TASK_WAIT_PENDING = -3, TASK_WAIT_TIMEOUT = 0, TASK_WAIT_OK = 1
} task_wait_result;

typedef struct {
    unsigned int current_id, active, ready, sleeping, zombies, switches;
    unsigned int demo_a, demo_b, preemptions, wakeups, sleeps, idle_ticks;
    unsigned int deferred_ticks, current_ticks, total_ticks;
    unsigned int blocked, blocks, signals, timeouts;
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

/* Low-level single-CPU IRQ exclusion. Save/restore strictly nested.
   *_locked APIs require IF clear. Only call task_wait_locked in foreground
   with original IF set, and never while preemption is excluded.
   The predicate check and enqueue share the SAME IRQ-off region.
   Return from wait still has IF clear. Timeout 0 polls; FOREVER is untimed.
   owner points to the live mutex owner ID for cycle detection, or NULL.
   A wake publishes READY but does not switch from an IRQ. */
arch_irq_state_t task_irq_save(void);
void task_irq_restore(arch_irq_state_t flags);
int task_blocking_allowed_locked(arch_irq_state_t original_flags);
task_wait_result task_wait_locked(task_wait_queue *q, unsigned int timeout,
                                  arch_irq_state_t original_flags,
                                  const unsigned int *owner);
int task_wait_wake_one_locked(task_wait_queue *q, unsigned int *woken_id);
/* Internal mutex ownership accounting; TASK_NO_OWNER denotes no task. */
void task_mutex_transfer_locked(unsigned int old_id, unsigned int new_id);

/* ONLY the common interrupt dispatcher calls these with IF clear.
   Return the actual saved stack frame that IRETD must consume. */
interrupt_frame *task_schedule_trap(interrupt_frame *frame);
interrupt_frame *task_schedule_tick(interrupt_frame *frame);
#endif
