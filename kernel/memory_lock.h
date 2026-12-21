#ifndef SNAROS_MEMORY_LOCK_H
#define SNAROS_MEMORY_LOCK_H
/* Foreground-only memory transactions. Nested allocator calls are safe;
   IRQ0/IRQ1 still run, but IRQ0 may not switch tasks while held.
   Hosted allocator regression tests have no hardware scheduler. */
#if defined(SNAROS_TEST) && !defined(SNAROS_SCHED_TEST)
static inline void memory_lock(void) {}
static inline void memory_unlock(void) {}
#else
#include "task.h"
static inline void memory_lock(void) { task_preempt_disable(); }
static inline void memory_unlock(void) { task_preempt_enable(); }
#endif
#endif
