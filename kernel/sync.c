#include "sync.h"
#include "timer.h"
#include "interrupts.h"

#define SYNC_MUTEX_MAGIC 0x4D555458u
#define SYNC_SEM_MAGIC   0x53454D41u
#define SYNC_SPIN_MAGIC  0x5350494Eu

static unsigned int sync_handoffs, sync_sem_grants, sync_deadlocks;
static unsigned int sync_spin_acquires, sync_spin_depth;
static int sync_test_passed;

static int sync_timeout_valid(unsigned int timeout)
{
    return timeout == TASK_WAIT_FOREVER || timeout <= 0x7FFFFFFFu;
}

void sync_mutex_initialize(sync_mutex *m)
{
    if (m) *m = (sync_mutex){.magic = SYNC_MUTEX_MAGIC, .owner = TASK_NO_OWNER};
}

task_wait_result sync_mutex_lock(sync_mutex *m, unsigned int timeout)
{
    arch_irq_state_t flags = task_irq_save();
    task_wait_result result = TASK_WAIT_INVALID;
    if (!m || m->magic != SYNC_MUTEX_MAGIC || !sync_timeout_valid(timeout) || !task_blocking_allowed_locked(flags))
        goto done;
    unsigned int self = task_current_id();
    if (m->owner == self) {
        result = TASK_WAIT_DEADLOCK; /* explicitly nonrecursive */
    } else if (m->owner == TASK_NO_OWNER) {
        if (m->waiters.count) interrupts_panic("Unowned mutex has waiters");
        task_mutex_transfer_locked(TASK_NO_OWNER, self);
        m->owner = self;
        result = TASK_WAIT_OK;
    } else {
        result = task_wait_locked(&m->waiters, timeout, flags, &m->owner);
        if (result == TASK_WAIT_OK && m->owner != self)
            interrupts_panic("Mutex handoff lost");
    }
    if (result == TASK_WAIT_DEADLOCK) ++sync_deadlocks;
done:
    task_irq_restore(flags);
    return result;
}

int sync_mutex_unlock(sync_mutex *m)
{
    arch_irq_state_t flags = task_irq_save();
    unsigned int self = task_current_id();
    if (!m || m->magic != SYNC_MUTEX_MAGIC || !task_blocking_allowed_locked(flags) || m->owner != self) {
        task_irq_restore(flags);
        return 0;
    }
    unsigned int next = TASK_NO_OWNER;
    if (task_wait_wake_one_locked(&m->waiters, &next)) ++sync_handoffs;
    /* No contender can run until IF is restored. Reserve ownership for
       FIFO head now, rather than allowing an unrelated task to steal it. */
    task_mutex_transfer_locked(self, next);
    m->owner = next;
    task_irq_restore(flags);
    return 1;
}

int sync_semaphore_initialize(sync_semaphore *s, unsigned int initial,
                              unsigned int maximum)
{
    if (!s || !maximum || initial > maximum) return 0;
    *s = (sync_semaphore){.magic = SYNC_SEM_MAGIC, .count = initial, .maximum = maximum};
    return 1;
}

task_wait_result sync_semaphore_wait(sync_semaphore *s, unsigned int timeout)
{
    arch_irq_state_t flags = task_irq_save();
    task_wait_result result = TASK_WAIT_INVALID;
    if (!s || s->magic != SYNC_SEM_MAGIC || !s->maximum || s->count > s->maximum ||
        !sync_timeout_valid(timeout) || !task_blocking_allowed_locked(flags))
        goto done;
    if (s->count) {
        if (s->waiters.count) interrupts_panic("Semaphore count with waiters");
        --s->count;
        result = TASK_WAIT_OK;
    } else {
        /* A signal transfers one permit directly to its selected waiter. */
        result = task_wait_locked(&s->waiters, timeout, flags, 0);
    }
done:
    task_irq_restore(flags);
    return result;
}

int sync_semaphore_post(sync_semaphore *s)
{
    arch_irq_state_t flags = task_irq_save();
    int ok = 0;
    if (s && s->magic == SYNC_SEM_MAGIC && s->maximum && s->count <= s->maximum) {
        if (s->waiters.count && s->count)
            interrupts_panic("Semaphore count with waiters");
        if (task_wait_wake_one_locked(&s->waiters, 0)) {
            ++sync_sem_grants;
            ok = 1;
        } else if (s->count < s->maximum) {
            ++s->count;
            ok = 1;
        }
    }
    task_irq_restore(flags);
    return ok;
}

void sync_spin_initialize(sync_spinlock *lock)
{
    if (lock) *lock = (sync_spinlock){.magic = SYNC_SPIN_MAGIC};
}

int sync_spin_try_lock_irqsave(sync_spinlock *lock, sync_spin_token *token)
{
    arch_irq_state_t flags = task_irq_save();
    if (!lock || lock->magic != SYNC_SPIN_MAGIC || !token || token->lock || lock->depth || sync_spin_depth == 0xFFFFFFFFu) {
        task_irq_restore(flags);
        return 0;
    }
    task_preempt_disable(); /* software yield with IF clear must not switch */
    lock->depth = ++sync_spin_depth;
    lock->owner = task_current_id();
    *token = (sync_spin_token){lock, flags, lock->depth};
    ++sync_spin_acquires;
    return 1; /* intentionally leaves IF clear */
}

int sync_spin_unlock_irqrestore(sync_spin_token *token)
{
    arch_irq_state_t flags = task_irq_save();
    if (!token || !token->lock || !token->depth ||
        arch_irq_state_enabled(flags) || token->depth != sync_spin_depth ||
        token->lock->magic != SYNC_SPIN_MAGIC ||
        token->lock->depth != token->depth ||
        token->lock->owner != task_current_id()) {
        task_irq_restore(flags);
        return 0;
    }
    unsigned int original = token->flags;
    token->lock->owner = token->lock->depth = 0;
    --sync_spin_depth;
    *token = (sync_spin_token){0};
    task_preempt_enable(); /* IF is still clear until restore below */
    task_irq_restore(original);
    return 1;
}

int sync_get_stats(sync_stats *out)
{
    if (!out) return 0;
    arch_irq_state_t flags = task_irq_save();
    *out = (sync_stats){sync_handoffs, sync_sem_grants, sync_deadlocks,
                        sync_spin_acquires, sync_test_passed};
    task_irq_restore(flags);
    return 1;
}

/* Real task tests. Root runs these after Phase 14 IRQ tests, before workers.
   Each wait for a worker state is bounded by timer ticks. On failure kernel
   panics instead of proceeding with live test objects/tasks. */
static sync_mutex sync_test_m1, sync_test_m2;
static sync_semaphore sync_test_sem;
static volatile unsigned int sync_test_order[2], sync_test_index, sync_test_error;
static volatile task_wait_result sync_test_timeout_m, sync_test_timeout_s;

static int sync_wait_state(unsigned int id, task_state state)
{
    if (!id) return 0;
    unsigned int deadline = timer_deadline_after_ms(3000);
    for (;;) {
        task_state actual = task_get_state(id);
        if (actual == state) return 1;
        if (actual == TASK_ZOMBIE || actual == TASK_UNKNOWN ||
            timer_deadline_reached(timer_ticks(), deadline)) return 0;
        if (!task_sleep_ticks(1)) return 0;
    }
}

static int sync_join_test(unsigned int id)
{
    return sync_wait_state(id, TASK_ZOMBIE) && task_reap(id);
}

static void sync_fifo_worker(void *arg)
{
    unsigned int n = (unsigned int)(__UINTPTR_TYPE__)arg;
    if (sync_mutex_unlock(&sync_test_m1) ||
        sync_mutex_lock(&sync_test_m1, TASK_WAIT_FOREVER) != TASK_WAIT_OK)
        { sync_test_error = 1; return; }
    if (sync_test_index >= 2u) sync_test_error = 1;
    else sync_test_order[sync_test_index++] = n;
    if (!sync_mutex_unlock(&sync_test_m1)) sync_test_error = 1;
}

static void sync_timeout_worker(void *arg)
{
    (void)arg;
    sync_test_timeout_m = sync_mutex_lock(&sync_test_m1, 5);
    if (sync_test_timeout_m == TASK_WAIT_OK) (void)sync_mutex_unlock(&sync_test_m1);
    sync_test_timeout_s = sync_semaphore_wait(&sync_test_sem, 5);
}

static void sync_cycle_worker(void *arg)
{
    (void)arg;
    if (sync_mutex_lock(&sync_test_m2, TASK_WAIT_FOREVER) != TASK_WAIT_OK)
        { sync_test_error = 1; return; }
    if (sync_mutex_lock(&sync_test_m1, TASK_WAIT_FOREVER) != TASK_WAIT_OK)
        sync_test_error = 1;
    else if (!sync_mutex_unlock(&sync_test_m1)) sync_test_error = 1;
    if (!sync_mutex_unlock(&sync_test_m2)) sync_test_error = 1;
}

static void sync_sem_worker(void *arg)
{
    unsigned int n = (unsigned int)(__UINTPTR_TYPE__)arg;
    if (sync_semaphore_wait(&sync_test_sem, TASK_WAIT_FOREVER) != TASK_WAIT_OK)
        { sync_test_error = 1; return; }
    /* Root wakes and joins one waiter at a time, so no concurrent write. */
    if (sync_test_index >= 2u) sync_test_error = 1;
    else sync_test_order[sync_test_index++] = n;
}

int sync_runtime_self_test(void)
{
    if (sync_test_passed || task_current_id()) return 0;
    sync_spinlock a = {0}, b = {0};
    sync_spin_token x = {0}, y = {0}, z = {0};
    sync_mutex bad_m = {0};
    sync_semaphore bad_s = {0};
    if (sync_mutex_lock(&bad_m, 0) != TASK_WAIT_INVALID ||
        sync_mutex_unlock(&bad_m) ||
        sync_semaphore_wait(&bad_s, 0) != TASK_WAIT_INVALID ||
        sync_semaphore_post(&bad_s) ||
        sync_spin_try_lock_irqsave(&a, &z)) return 0;
    sync_spin_initialize(&a);
    sync_spin_initialize(&b);
    if (!sync_spin_try_lock_irqsave(&a, &x) ||
        sync_spin_try_lock_irqsave(&a, &z) ||
        sync_spin_try_lock_irqsave(&b, &x) ||
        !sync_spin_try_lock_irqsave(&b, &y) ||
        sync_spin_unlock_irqrestore(&x) || task_yield() || task_sleep_ticks(1) ||
        !sync_spin_unlock_irqrestore(&y) || !sync_spin_unlock_irqrestore(&x) ||
        sync_spin_unlock_irqrestore(&x)) return 0;
    arch_irq_state_t flags = task_irq_save();
    int if_ok = !!arch_irq_state_enabled(flags);
    task_irq_restore(flags);
    if (!if_ok) return 0;

    sync_mutex_initialize(&sync_test_m1);
    sync_mutex_initialize(&sync_test_m2);
    if (!sync_semaphore_initialize(&sync_test_sem, 1, 2) ||
        sync_semaphore_initialize(&sync_test_sem, 3, 2) ||
        sync_semaphore_wait(&sync_test_sem, 0) != TASK_WAIT_OK ||
        sync_semaphore_wait(&sync_test_sem, 0) != TASK_WAIT_TIMEOUT ||
        !sync_semaphore_post(&sync_test_sem) || !sync_semaphore_post(&sync_test_sem) ||
        sync_semaphore_post(&sync_test_sem) ||
        sync_semaphore_wait(&sync_test_sem, 0) != TASK_WAIT_OK ||
        sync_semaphore_wait(&sync_test_sem, 0) != TASK_WAIT_OK ||
        sync_semaphore_wait(&sync_test_sem, 0x80000000u) != TASK_WAIT_INVALID ||
        sync_mutex_unlock(&sync_test_m1) ||
        sync_mutex_lock(&sync_test_m1, 0) != TASK_WAIT_OK ||
        sync_mutex_lock(&sync_test_m1, 0) != TASK_WAIT_DEADLOCK) return 0;

    sync_test_error = sync_test_index = 0;
    unsigned int first = task_create(sync_fifo_worker, (void *)1);
    if (!sync_wait_state(first, TASK_BLOCKED)) return 0;
    unsigned int second = task_create(sync_fifo_worker, (void *)2);
    if (!sync_wait_state(second, TASK_BLOCKED) ||
        sync_test_m1.waiters.count != 2 ||
        !sync_mutex_unlock(&sync_test_m1) ||
        !sync_join_test(first) || !sync_join_test(second) ||
        sync_test_error || sync_test_index != 2 ||
        sync_test_order[0] != 1 || sync_test_order[1] != 2 ||
        sync_test_m1.owner != TASK_NO_OWNER || sync_test_m1.waiters.count) return 0;

    if (sync_mutex_lock(&sync_test_m1, 0) != TASK_WAIT_OK) return 0;
    sync_test_timeout_m = sync_test_timeout_s = TASK_WAIT_PENDING;
    first = task_create(sync_timeout_worker, 0);
    if (!sync_join_test(first) ||
        sync_test_timeout_m != TASK_WAIT_TIMEOUT ||
        sync_test_timeout_s != TASK_WAIT_TIMEOUT ||
        sync_test_m1.waiters.count || sync_test_sem.waiters.count ||
        sync_test_m1.owner != task_current_id() ||
        !sync_mutex_unlock(&sync_test_m1)) return 0;

    if (sync_mutex_lock(&sync_test_m1, 0) != TASK_WAIT_OK) return 0;
    first = task_create(sync_cycle_worker, 0);
    if (!sync_wait_state(first, TASK_BLOCKED) ||
        sync_mutex_lock(&sync_test_m2, 20) != TASK_WAIT_DEADLOCK ||
        sync_mutex_unlock(&sync_test_m2) ||
        !sync_mutex_unlock(&sync_test_m1) || !sync_join_test(first) ||
        sync_test_error || sync_test_m2.owner != TASK_NO_OWNER ||
        sync_test_m1.owner != TASK_NO_OWNER) return 0;

    sync_test_index = 0;
    first = task_create(sync_sem_worker, (void *)1);
    if (!sync_wait_state(first, TASK_BLOCKED)) return 0;
    second = task_create(sync_sem_worker, (void *)2);
    if (!sync_wait_state(second, TASK_BLOCKED) || !sync_semaphore_post(&sync_test_sem) ||
        !sync_join_test(first) || task_get_state(second) != TASK_BLOCKED ||
        sync_semaphore_wait(&sync_test_sem, 0) != TASK_WAIT_TIMEOUT ||
        !sync_semaphore_post(&sync_test_sem) || !sync_join_test(second) ||
        sync_test_index != 2 || sync_test_order[0] != 1 || sync_test_order[1] != 2 ||
        sync_test_error || sync_test_sem.count || sync_test_sem.waiters.count ||
        !task_validate()) return 0;

    sync_test_passed = 1;
    return 1;
}
