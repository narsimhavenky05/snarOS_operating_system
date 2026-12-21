#ifndef SNAROS_TASK_H
#define SNAROS_TASK_H

#include "vmm.h"

#define TASK_MAX_TASKS (VMM_STACK_SLOTS + 1u) /* bootstrap + eight workers */
#define TASK_STACK_BYTES (VMM_STACK_PAGES * VMM_PAGE_SIZE)

typedef enum {
    TASK_UNKNOWN = 0, TASK_READY, TASK_RUNNING, TASK_ZOMBIE
} task_state;
typedef void (*task_entry)(void *arg);

typedef struct {
    unsigned int current_id, active, ready, zombies, switches;
    unsigned int demo_a, demo_b;
    int self_test_ok;
} task_stats;

/* Cooperative foreground-only API, single CPU, ring 0, integer-only.
   No calls from ISRs; never yield while holding a lock/critical section.
   Task 0 is the boot/editor task; IDs 1+ are heap-owned workers. */
int task_initialize(void);
int task_self_test(void);
unsigned int task_create(task_entry entry, void *arg); /* 0 means failure */
int task_yield(void); /* 1 when another task ran; 0 if alone/uninitialized */
__attribute__((noreturn)) void task_exit(void);
int task_reap(unsigned int id); /* root only; zombie only */
unsigned int task_current_id(void);
task_state task_get_state(unsigned int id);
int task_get_stats(task_stats *out);
int task_validate(void);
int task_demo_start(void); /* start exactly two persistent demonstration tasks */
void task_run_guard_test(void); /* only called by deliberate exception build */

#endif
