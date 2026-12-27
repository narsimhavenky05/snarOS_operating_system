#ifndef SNAROS_SYNC_H
#define SNAROS_SYNC_H
#include "task.h"

/* Single-CPU, ring-0 synchronization. No dynamic allocation.
   Initialize before publishing. Do not copy/reinitialize live objects.
   Mutex/semaphore waits are foreground-only with IF set and no preempt lock.
   Poll uses timeout=0; finite timeouts <= 0x7FFFFFFF; FOREVER is untimed.
   Objects must outlive all waiters/owners. */

typedef struct {
    unsigned int magic, owner;
    task_wait_queue waiters;
} sync_mutex;

typedef struct {
    unsigned int magic, count, maximum;
    task_wait_queue waiters;
} sync_semaphore;

/* IRQ-save spin style lock for this UP kernel: try only, NEVER busy-wait.
   Holding it prevents IRQs AND task switching. Strict LIFO nesting.
   Foreground-only; zero-initialize token, then keep it with acquiring task. */
typedef struct { unsigned int magic, depth, owner; } sync_spinlock;
typedef struct {
    sync_spinlock *lock;
    arch_irq_state_t flags;
    unsigned int depth;
} sync_spin_token;

typedef struct {
    unsigned int handoffs, semaphore_grants, deadlocks, spin_acquires;
    int self_test_ok;
} sync_stats;

void sync_mutex_initialize(sync_mutex *m);
task_wait_result sync_mutex_lock(sync_mutex *m, unsigned int timeout);
int sync_mutex_unlock(sync_mutex *m);

int sync_semaphore_initialize(sync_semaphore *s, unsigned int initial,
                              unsigned int maximum);
task_wait_result sync_semaphore_wait(sync_semaphore *s, unsigned int timeout);
/* IRQ-safe nonblocking post, for a previously initialized live semaphore.
   Wakes first waiter or increments count; false on overflow/invalid. */
int sync_semaphore_post(sync_semaphore *s);

void sync_spin_initialize(sync_spinlock *lock);
int sync_spin_try_lock_irqsave(sync_spinlock *lock, sync_spin_token *token);
int sync_spin_unlock_irqrestore(sync_spin_token *token);

int sync_runtime_self_test(void);
int sync_get_stats(sync_stats *out);
#endif
