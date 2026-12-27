#include "task.h"
#include "heap.h"
#include "pmm.h"
#include "interrupts.h"
#include "timer.h"
#include "sync.h"

#define TASK_CANARY 0x5354414Bu
#define TASK_LOW_PAD 16u
#define TASK_ROOT_LOW 0x80000u
#define TASK_ROOT_TOP 0x90000u

typedef __UINTPTR_TYPE__ task_word;
#ifdef SNAROS_SCHED_TEST
extern unsigned int task_test_irq_save(void);
extern void task_test_irq_restore(unsigned int);
extern task_word task_test_read_sp(void);
extern void task_test_trap(void);
#else
_Static_assert(sizeof(task_word) == 4, "i386 task context must be 32-bit");
#endif
#define TASK_FRAME_BYTES (sizeof(interrupt_frame) + 4u)
#define NO_SLOT TASK_MAX_TASKS

typedef struct {
    unsigned int id;
    task_state state;
    interrupt_frame *frame;
    task_word low, top;
    task_entry entry;
    void *arg;
    unsigned int wake_tick, cpu_ticks;
    task_wait_queue *wait_queue;
    const unsigned int *wait_owner;
    unsigned int wait_timed, held_mutexes;
    task_wait_result wait_result;
} task_control_block;

static task_control_block root_task;
static task_control_block *task_slots[TASK_MAX_TASKS];
static unsigned int task_current_slot, task_next_id, task_initialized;
static unsigned int task_switch_count, task_test_passed;
static unsigned int task_demo_started;
static volatile unsigned int task_demo_a, task_demo_b;
static unsigned int task_runtime_enabled, task_runtime_test_passed;
static unsigned int task_idle_slot = NO_SLOT;
static unsigned int task_slice, task_preemptions, task_wakeups, task_sleeps;
static unsigned int task_idle_ticks, task_total_ticks, task_deferred_ticks;
static unsigned int preempt_depth;
static unsigned int task_blocks, task_signals, task_timeouts;
static sync_mutex task_demo_mutex;
/* Assembly probe accesses these two volatile words by symbol. */
volatile unsigned int task_probe_entered, task_probe_release;
static volatile unsigned int task_probe_result;
extern int task_irq_register_probe(void);
extern int task_register_probe(void);

unsigned int task_irq_save(void)
{
#ifdef SNAROS_SCHED_TEST
    return task_test_irq_save();
#else
    unsigned int flags;
    __asm__ volatile ("pushfl; popl %0; cli" : "=r"(flags) : : "memory", "cc");
    return flags & TASK_IF;
#endif
}

void task_irq_restore(unsigned int flags)
{
#ifdef SNAROS_SCHED_TEST
    task_test_irq_restore(flags & TASK_IF);
#else
    if (flags & TASK_IF) __asm__ volatile ("sti" ::: "memory");
    else __asm__ volatile ("cli" ::: "memory");
#endif
}

static task_word task_read_sp(void)
{
    task_word sp;
#ifdef SNAROS_SCHED_TEST
    sp = task_test_read_sp();
#else
    __asm__ volatile ("mov %%esp, %0" : "=r"(sp));
#endif
    return sp;
}

/* No switch can occur while a foreground exclusion is nested.
   IRQ0 still accounts time and wakes sleepers. IRQ handlers do not
   acquire foreground locks or touch allocation metadata. */
void task_preempt_disable(void)
{
    unsigned int flags = task_irq_save();
    if (preempt_depth == 0xFFFFFFFFu)
        interrupts_panic("Preemption depth overflow");
    ++preempt_depth;
    task_irq_restore(flags);
}

void task_preempt_enable(void)
{
    unsigned int flags = task_irq_save();
    if (!preempt_depth) interrupts_panic("Preemption depth underflow");
    --preempt_depth;
    task_irq_restore(flags);
}

static void task_trap(void)
{
#ifdef SNAROS_SCHED_TEST
    task_test_trap();
#else
    __asm__ volatile ("int $0x30" ::: "memory", "cc");
#endif
}

static unsigned int task_guard_address(unsigned int slot)
{
    return VMM_STACK_BASE + (slot - 1u) * VMM_STACK_SLOT_BYTES;
}

static unsigned int task_find_slot(unsigned int id)
{
    for (unsigned int i = 0; i < TASK_MAX_TASKS; ++i)
        if (task_slots[i] && task_slots[i]->id == id) return i;
    return TASK_MAX_TASKS;
}

int task_blocking_allowed_locked(unsigned int flags)
{
    return task_runtime_enabled && (flags & TASK_IF) && !preempt_depth &&
           task_current_slot != task_idle_slot &&
           task_slots[task_current_slot]->state == TASK_RUNNING;
}

/* Follow live owner fields rather than cached IDs, since a direct mutex
   handoff can change who the remaining FIFO waiters depend on. */
static int task_wait_cycle(const unsigned int *owner)
{
    unsigned int current = task_slots[task_current_slot]->id;
    for (unsigned int n = 0; owner && n < TASK_MAX_TASKS; ++n) {
        unsigned int id = *owner;
        if (id == TASK_NO_OWNER) return 0;
        if (id == current) return 1;
        unsigned int slot = task_find_slot(id);
        if (slot == NO_SLOT || task_slots[slot]->state == TASK_ZOMBIE)
            interrupts_panic("Invalid mutex wait owner");
        const task_control_block *t = task_slots[slot];
        owner = t->state == TASK_BLOCKED ? t->wait_owner : 0;
    }
    return owner != 0; /* bounded; never chase an unbounded owner chain */
}

static int task_wait_member(const task_control_block *t)
{
    const task_wait_queue *q = t->wait_queue;
    if (!q || !q->count || q->count > TASK_MAX_TASKS) return 0;
    unsigned int matches = 0;
    for (unsigned int i = 0; i < q->count; ++i) {
        unsigned int slot = task_find_slot(q->ids[i]);
        if (slot == NO_SLOT || task_slots[slot]->state != TASK_BLOCKED ||
            task_slots[slot]->wait_queue != q) return 0;
        if (q->ids[i] == t->id) ++matches;
        for (unsigned int j = 0; j < i; ++j)
            if (q->ids[i] == q->ids[j]) return 0;
    }
    return matches == 1;
}

static void task_wait_complete_locked(task_control_block *t, task_wait_result result)
{
    if (t->state != TASK_BLOCKED || !task_wait_member(t) ||
        t->wait_result != TASK_WAIT_PENDING)
        interrupts_panic("Wait queue membership corrupt");
    task_wait_queue *q = t->wait_queue;
    unsigned int i = 0;
    while (q->ids[i] != t->id) ++i;
    while (i + 1u < q->count) {
        q->ids[i] = q->ids[i + 1u];
        ++i;
    }
    q->ids[--q->count] = 0;
    t->wait_queue = 0;
    t->wait_owner = 0;
    t->wait_timed = 0;
    t->wait_result = result;
    t->state = TASK_READY;
    if (result == TASK_WAIT_OK) ++task_signals;
    else ++task_timeouts;
}

int task_wait_wake_one_locked(task_wait_queue *q, unsigned int *woken_id)
{
    if (!q || !q->count) return 0;
    if (q->count > TASK_MAX_TASKS) interrupts_panic("Wait queue overflow");
    unsigned int id = q->ids[0], slot = task_find_slot(id);
    if (slot == NO_SLOT || task_slots[slot]->wait_queue != q)
        interrupts_panic("Invalid wait queue head");
    task_wait_complete_locked(task_slots[slot], TASK_WAIT_OK);
    if (woken_id) *woken_id = id;
    return 1;
}

task_wait_result task_wait_locked(task_wait_queue *q, unsigned int timeout,
                                  unsigned int flags, const unsigned int *owner)
{
    if (!q || !task_blocking_allowed_locked(flags) ||
        (timeout != TASK_WAIT_FOREVER && timeout > 0x7FFFFFFFu))
        return TASK_WAIT_INVALID;
    if (owner && task_wait_cycle(owner)) return TASK_WAIT_DEADLOCK;
    if (!timeout) return TASK_WAIT_TIMEOUT;
    task_control_block *t = task_slots[task_current_slot];
    if (q->count >= TASK_MAX_TASKS || t->wait_queue ||
        t->wait_result == TASK_WAIT_PENDING)
        interrupts_panic("Invalid task wait insertion");
    t->wait_queue = q;
    t->wait_owner = owner;
    t->wait_timed = timeout != TASK_WAIT_FOREVER;
    t->wake_tick = timer_ticks() + timeout;
    t->wait_result = TASK_WAIT_PENDING;
    q->ids[q->count++] = t->id;
    t->state = TASK_BLOCKED;
    ++task_blocks;
    task_trap();
    /* The saved software trap frame had IF clear. The caller still owns
       the exclusion and can consume the grant before restoring flags. */
    task_wait_result result = t->wait_result;
    if (task_slots[task_current_slot] != t || t->state != TASK_RUNNING ||
        t->wait_queue || (result != TASK_WAIT_OK && result != TASK_WAIT_TIMEOUT))
        interrupts_panic("Invalid resumed wait");
    t->wait_result = TASK_WAIT_TIMEOUT;
    return result;
}

void task_mutex_transfer_locked(unsigned int old_id, unsigned int new_id)
{
    if (old_id != TASK_NO_OWNER) {
        unsigned int slot = task_find_slot(old_id);
        if (slot == NO_SLOT || !task_slots[slot]->held_mutexes)
            interrupts_panic("Mutex owner accounting lost");
        --task_slots[slot]->held_mutexes;
    }
    if (new_id != TASK_NO_OWNER) {
        unsigned int slot = task_find_slot(new_id);
        if (slot == NO_SLOT || task_slots[slot]->state == TASK_ZOMBIE ||
            task_slots[slot]->held_mutexes == 0xFFFFFFFFu)
            interrupts_panic("Invalid mutex owner transfer");
        ++task_slots[slot]->held_mutexes;
    }
}

/* A suspended frame must fit entirely in its own stack. POPAD ignores
   esp_saved; IRETD consumes the remaining three same-ring words. */
static int frame_valid(const task_control_block *t, const interrupt_frame *f,
                       unsigned int slot)
{
    task_word p = (task_word)f;
    task_word minimum = t->low + (slot ? TASK_LOW_PAD : 0u);
    return p >= minimum && p <= t->top - sizeof *f &&
           !(p & 3u) && (f->cs & 0xFFFFu) == 0x08u && (f->eflags & 2u);
}

static int task_stack_valid(unsigned int slot, const task_control_block *t)
{
    unsigned int pa;
    if (slot) {
        unsigned int guard = task_guard_address(slot);
        if (t->low != guard + VMM_PAGE_SIZE ||
            t->top != t->low + TASK_STACK_BYTES ||
            vmm_translate(guard, &pa))
            return 0;
        for (unsigned int i = 0; i < VMM_STACK_PAGES; ++i)
            if (!vmm_translate((unsigned int)t->low + i * VMM_PAGE_SIZE, &pa))
                return 0;
        const volatile unsigned int *canary =
            (const volatile unsigned int *)t->low;
        for (unsigned int i = 0; i < TASK_LOW_PAD / sizeof *canary; ++i)
            if (canary[i] != TASK_CANARY) return 0;
    }
    if (slot == task_current_slot) {
        task_word sp = task_read_sp();
        return sp >= t->low + (slot ? TASK_LOW_PAD : 0u) && sp < t->top;
    }
    return frame_valid(t, t->frame, slot);
}

static int task_validate_locked(void)
{
    if (!task_initialized || task_current_slot >= TASK_MAX_TASKS ||
        task_slots[0] != &root_task || root_task.id != 0 ||
        !task_slots[task_current_slot])
        return 0;
    unsigned int running = 0;
    for (unsigned int slot = 0; slot < TASK_MAX_TASKS; ++slot) {
        const task_control_block *t = task_slots[slot];
        if (!t) continue;
        if (t->state == TASK_RUNNING) {
            if (slot != task_current_slot) return 0;
            ++running;
        } else if (t->state != TASK_READY && t->state != TASK_ZOMBIE &&
                   t->state != TASK_SLEEPING && t->state != TASK_BLOCKED) {
            return 0;
        }
        if (t->state == TASK_BLOCKED) {
            if (t->wait_result != TASK_WAIT_PENDING || !task_wait_member(t)) return 0;
        } else if (t->wait_queue || t->wait_owner || t->wait_timed ||
                   t->wait_result == TASK_WAIT_PENDING) return 0;
        if (t->state == TASK_ZOMBIE && t->held_mutexes) return 0;
        if ((slot == 0 && t->state == TASK_ZOMBIE) ||
            (slot == task_idle_slot && t->state != TASK_READY && t->state != TASK_RUNNING) ||
            (slot && (!t->id || !t->entry)) || !task_stack_valid(slot, t))
            return 0;
        for (unsigned int j = 0; j < slot; ++j)
            if (task_slots[j] && task_slots[j]->id == t->id) return 0;
    }
    return running == 1u;
}

int task_validate(void)
{
    unsigned int flags = task_irq_save();
    int ok = task_validate_locked();
    task_irq_restore(flags);
    return ok;
}

int task_initialize(void)
{
    unsigned int flags = task_irq_save();
    if (task_initialized || (flags & TASK_IF) ||
        !vmm_stack_available() || !heap_validate()) {
        task_irq_restore(flags);
        return 0;
    }
    root_task.id = 0;
    root_task.state = TASK_RUNNING;
    root_task.low = TASK_ROOT_LOW;
    root_task.top = TASK_ROOT_TOP;
    task_slots[0] = &root_task;
    task_current_slot = 0;
    task_next_id = 1;
    task_initialized = 1;
    return task_validate(); /* caller keeps IF disabled */
}

static __attribute__((noreturn)) void task_bootstrap(void)
{
    if (!task_validate() || task_current_slot == 0)
        interrupts_panic("Invalid new task context");
    task_control_block *t = task_slots[task_current_slot];
    /* Initial IF is already restored by IRETD. */
    t->entry(t->arg);
    task_exit(); /* returning from entry is a normal termination */
}

static void task_release_pages(unsigned int low, unsigned int count)
{
    while (count) {
        --count;
        if (!vmm_stack_unmap_page(low + count * VMM_PAGE_SIZE))
            interrupts_panic("Task stack frame ownership lost");
    }
}

unsigned int task_create(task_entry entry, void *arg)
{
    unsigned int flags = task_irq_save();
    if (!task_initialized || !entry || !task_next_id || task_next_id == TASK_NO_OWNER) {
        task_irq_restore(flags);
        return 0;
    }
    if (!task_validate()) interrupts_panic("Task list or stack corrupt");
    unsigned int slot = 1;
    while (slot < TASK_MAX_TASKS && task_slots[slot]) ++slot;
    if (slot == TASK_MAX_TASKS) {
        task_irq_restore(flags);
        return 0;
    }

    unsigned int guard = task_guard_address(slot);
    unsigned int low = guard + VMM_PAGE_SIZE;
    unsigned int pa, mapped = 0;
    if (vmm_translate(guard, &pa))
        interrupts_panic("Task guard page unexpectedly mapped");
    while (mapped < VMM_STACK_PAGES) {
        unsigned int va = low + mapped * VMM_PAGE_SIZE;
        if (vmm_translate(va, &pa))
            interrupts_panic("Task slot unexpectedly mapped");
        if (!vmm_stack_map_page(va)) {
            task_release_pages(low, mapped);
            task_irq_restore(flags);
            return 0;
        }
        ++mapped;
    }

    task_control_block *t = kcalloc(1, sizeof *t);
    if (!t) {
        task_release_pages(low, mapped);
        task_irq_restore(flags);
        return 0;
    }
    volatile unsigned int *canary = (volatile unsigned int *)(task_word)low;
    for (unsigned int i = 0; i < TASK_LOW_PAD / sizeof *canary; ++i)
        canary[i] = TASK_CANARY;

    t->id = task_next_id++;
    t->state = TASK_READY;
    t->low = low;
    t->top = low + TASK_STACK_BYTES;
    t->entry = entry;
    t->arg = arg;
    /* Synthetic normalized interrupt frame, plus dummy return address.
       IRETD leaves ESP=top-4, the i386 C function entry alignment. */
    interrupt_frame *frame = (interrupt_frame *)(t->top - TASK_FRAME_BYTES);
    *frame = (interrupt_frame){0};
    frame->esp_saved = (unsigned int)(task_word)frame + 32u;
    frame->eip = (unsigned int)(task_word)task_bootstrap;
    frame->cs = 0x08u;
    frame->eflags = 2u | (task_runtime_enabled ? TASK_IF : flags);
    *(unsigned int *)(t->top - 4u) = 0;
    t->frame = frame;
    task_slots[slot] = t;
    if (!task_validate()) interrupts_panic("Constructed task context invalid");
    unsigned int id = t->id;
    task_irq_restore(flags);
    return id;
}

/* Normal tasks are round-robin; idle is only a fallback. Include the
   old task at the very end so a sole runnable task can keep executing. */
static unsigned int task_next_ready(void)
{
    for (unsigned int i = 1; i <= TASK_MAX_TASKS; ++i) {
        unsigned int slot = (task_current_slot + i) % TASK_MAX_TASKS;
        if (slot != task_idle_slot && task_slots[slot] &&
            task_slots[slot]->state == TASK_READY)
            return slot;
    }
    if (task_idle_slot != NO_SLOT &&
        task_slots[task_idle_slot]->state == TASK_READY)
        return task_idle_slot;
    return NO_SLOT;
}

static interrupt_frame *task_switch_frame(interrupt_frame *frame, int timer)
{
    unsigned int old = task_current_slot;
    task_control_block *from = task_slots[old];
    if (!task_stack_valid(old, from) || !frame_valid(from, frame, old))
        interrupts_panic("Outgoing interrupt frame/stack corrupt");
    from->frame = frame;
    if (from->state == TASK_RUNNING) from->state = TASK_READY;
    else if (from->state != TASK_SLEEPING && from->state != TASK_ZOMBIE &&
             from->state != TASK_BLOCKED)
        interrupts_panic("Invalid outgoing task state");
    unsigned int next = task_next_ready();
    if (next == NO_SLOT) interrupts_panic("No runnable task or idle");
    task_control_block *to = task_slots[next];
    if (!task_stack_valid(next, to) || !frame_valid(to, to->frame, next))
        interrupts_panic("Incoming interrupt frame/stack corrupt");
    to->state = TASK_RUNNING;
    task_current_slot = next;
    task_slice = 0;
    if (next != old) {
        ++task_switch_count;
        if (timer) ++task_preemptions;
    }
    return to->frame;
}

/* PIC EOI already completed on IRQ0 calls. No allocation or blocking here.
   A timer can interrupt arbitrary C/assembly code; the normalized frame
   captures all integer registers and the original EFLAGS, not just ABI GPRs. */
interrupt_frame *task_schedule_tick(interrupt_frame *frame)
{
    if (!task_runtime_enabled) return frame;
    ++task_total_ticks;
    ++task_slots[task_current_slot]->cpu_ticks;
    if (task_current_slot == task_idle_slot) ++task_idle_ticks;
    unsigned int now = timer_ticks();
    for (unsigned int i = 0; i < TASK_MAX_TASKS; ++i) {
        task_control_block *t = task_slots[i];
        if (t && t->state == TASK_SLEEPING &&
            timer_deadline_reached(now, t->wake_tick)) {
            t->state = TASK_READY;
            ++task_wakeups;
        } else if (t && t->state == TASK_BLOCKED && t->wait_timed &&
                   timer_deadline_reached(now, t->wake_tick)) {
            task_wait_complete_locked(t, TASK_WAIT_TIMEOUT);
        }
    }
    if (task_slice < TASK_QUANTUM_TICKS) ++task_slice;
    if (task_slice < TASK_QUANTUM_TICKS && task_current_slot != task_idle_slot)
        return frame;
    if (preempt_depth) {
        ++task_deferred_ticks;
        return frame;
    }
    return task_switch_frame(frame, 1);
}

interrupt_frame *task_schedule_trap(interrupt_frame *frame)
{
    if (!task_initialized || preempt_depth)
        interrupts_panic("Illegal software scheduling trap");
    return task_switch_frame(frame, 0);
}

int task_yield(void)
{
    unsigned int flags = task_irq_save();
    if (!task_initialized || preempt_depth ||
        task_current_slot == task_idle_slot) {
        task_irq_restore(flags);
        return 0;
    }
    if (!task_validate_locked()) interrupts_panic("Task list or stack corrupt");
    unsigned int next = task_next_ready();
    if (next == NO_SLOT || next == task_idle_slot) {
        task_irq_restore(flags);
        return 0;
    }
    task_trap();
    task_irq_restore(flags);
    return 1;
}

int task_sleep_ticks(unsigned int ticks)
{
    unsigned int flags = task_irq_save();
    if (!task_runtime_enabled || !(flags & TASK_IF) || preempt_depth ||
        task_current_slot == task_idle_slot || ticks > 0x7FFFFFFFu) {
        task_irq_restore(flags);
        return 0;
    }
    if (!ticks) { task_irq_restore(flags); return task_yield(); }
    task_control_block *t = task_slots[task_current_slot];
    t->wake_tick = timer_ticks() + ticks;
    t->state = TASK_SLEEPING;
    ++task_sleeps;
    task_trap();
    task_irq_restore(flags);
    return 1;
}

__attribute__((noreturn)) void task_exit(void)
{
    (void)task_irq_save();
    if (!task_initialized || !task_current_slot ||
        task_current_slot == task_idle_slot || preempt_depth ||
        !task_validate_locked())
        interrupts_panic("Invalid task exit");
    if (task_slots[task_current_slot]->held_mutexes)
        interrupts_panic("Task exited while holding mutex");
    task_slots[task_current_slot]->state = TASK_ZOMBIE;
    task_trap();
    interrupts_panic("Terminated task resumed");
}

int task_reap(unsigned int id)
{
    unsigned int flags = task_irq_save();
    if (!task_initialized || task_current_slot != 0 || !id) {
        task_irq_restore(flags);
        return 0;
    }
    if (!task_validate()) interrupts_panic("Task list or stack corrupt");
    unsigned int slot = task_find_slot(id);
    if (slot == TASK_MAX_TASKS || slot == task_idle_slot ||
        task_slots[slot]->state != TASK_ZOMBIE) {
        task_irq_restore(flags);
        return 0;
    }
    task_control_block *t = task_slots[slot];
    unsigned int low = (unsigned int)t->low;
    task_slots[slot] = 0;
    task_release_pages(low, VMM_STACK_PAGES);
    if (!kfree(t)) interrupts_panic("Task TCB ownership lost");
    task_irq_restore(flags);
    return 1;
}

unsigned int task_current_id(void)
{
    return task_initialized ? task_slots[task_current_slot]->id : 0;
}

task_state task_get_state(unsigned int id)
{
    unsigned int flags = task_irq_save();
    unsigned int slot = task_initialized ? task_find_slot(id) : NO_SLOT;
    task_state state = slot == NO_SLOT ? TASK_UNKNOWN : task_slots[slot]->state;
    task_irq_restore(flags);
    return state;
}

int task_get_stats(task_stats *out)
{
    unsigned int flags = task_irq_save();
    if (!out || !task_initialized) { task_irq_restore(flags); return 0; }
    task_stats s = {0};
    s.current_id = task_current_id();
    s.switches = task_switch_count;
    s.demo_a = task_demo_a;
    s.demo_b = task_demo_b;
    s.self_test_ok = (int)task_test_passed;
    s.runtime_test_ok = (int)task_runtime_test_passed;
    s.preemptions = task_preemptions;
    s.wakeups = task_wakeups;
    s.sleeps = task_sleeps;
    s.idle_ticks = task_idle_ticks;
    s.total_ticks = task_total_ticks;
    s.current_ticks = task_slots[task_current_slot]->cpu_ticks;
    s.deferred_ticks = task_deferred_ticks;
    s.blocks = task_blocks;
    s.signals = task_signals;
    s.timeouts = task_timeouts;
    for (unsigned int i = 0; i < TASK_MAX_TASKS; ++i) {
        const task_control_block *t = task_slots[i];
        if (!t || i == task_idle_slot) continue;
        if (t->state == TASK_ZOMBIE) ++s.zombies;
        else {
            ++s.active;
            if (t->state == TASK_READY) ++s.ready;
            if (t->state == TASK_SLEEPING) ++s.sleeping;
            if (t->state == TASK_BLOCKED) ++s.blocked;
        }
    }
    *out = s;
    task_irq_restore(flags);
    return 1;
}

static unsigned int task_test_trace[4], task_test_length, task_test_failed;
static unsigned int task_test_ids[2];

static void task_test_entry(void *arg)
{
    unsigned int index = (unsigned int)(task_word)arg;
    volatile unsigned int local = 0xA55A1234u + index;
    unsigned int flags = task_irq_save();
    task_irq_restore(flags);
    if (index > 1u || flags || task_current_id() != task_test_ids[index] ||
        !task_validate() || task_test_length >= 4u) {
        task_test_failed = 1;
        return;
    }
    task_test_trace[task_test_length++] = index + 1u;
    /* This suspends inside assembly, then tests four i386 nonvolatile
       GPRs after resumption, in addition to the live local stack value. */
    if (!task_register_probe() || local != 0xA55A1234u + index ||
        task_current_id() != task_test_ids[index] || task_test_length >= 4u)
        task_test_failed = 1;
    else task_test_trace[task_test_length++] = index + 3u;
    if (index == 0) task_exit(); /* explicit exit; other task simply returns */
}

static void task_test_once(void *arg) { (void)arg; }

int task_self_test(void)
{
    unsigned int flags = task_irq_save();
    task_irq_restore(flags);
    if (flags || !task_validate() || task_current_slot != 0 || task_test_passed)
        return 0;
    unsigned int frames = pmm_free_frames(), pages = vmm_allocated_pages();
    heap_stats hs;
    if (!heap_get_stats(&hs) || hs.live_blocks || hs.mapped_bytes ||
        task_yield() || task_create(0, 0) || task_reap(0))
        return 0;
    task_test_length = task_test_failed = 0;
    task_test_ids[0] = task_create(task_test_entry, (void *)(task_word)0u);
    task_test_ids[1] = task_create(task_test_entry, (void *)(task_word)1u);
    if (!task_test_ids[0] || !task_test_ids[1] ||
        task_test_ids[0] == task_test_ids[1] || task_reap(task_test_ids[0]) ||
        !task_yield() || task_test_failed || task_test_length != 2u ||
        task_test_trace[0] != 1u || task_test_trace[1] != 2u ||
        task_get_state(task_test_ids[0]) != TASK_READY ||
        task_get_state(task_test_ids[1]) != TASK_READY ||
        !task_yield() || task_test_failed || task_test_length != 4u ||
        task_test_trace[2] != 3u || task_test_trace[3] != 4u ||
        task_get_state(task_test_ids[0]) != TASK_ZOMBIE ||
        task_get_state(task_test_ids[1]) != TASK_ZOMBIE ||
        task_yield() || !task_reap(task_test_ids[0]) ||
        !task_reap(task_test_ids[1]) || task_reap(task_test_ids[0]))
        return 0;

    /* Reuse slot 1 after reaping, with a fresh monotonic ID and stack. */
    unsigned int reused = task_create(task_test_once, 0);
    if (!reused || reused == task_test_ids[0] ||
        task_find_slot(reused) != 1u || !task_yield() ||
        task_get_state(reused) != TASK_ZOMBIE || !task_reap(reused) ||
        !heap_trim() || pmm_free_frames() != frames ||
        vmm_allocated_pages() != pages || !vmm_stack_available() ||
        !task_validate()) return 0;
    task_test_passed = 1;
    return 1;
}

static void task_idle(void *arg)
{
    (void)arg;
    for (;;) {
#ifndef SNAROS_SCHED_TEST
        __asm__ volatile ("sti; hlt" ::: "memory");
#endif
    }
}

int task_runtime_start(void)
{
    unsigned int flags = task_irq_save();
    if (flags || !task_test_passed || task_runtime_enabled ||
        task_current_slot || preempt_depth) {
        task_irq_restore(flags);
        return 0;
    }
    unsigned int id = task_create(task_idle, 0);
    if (!id) return 0;
    task_idle_slot = task_find_slot(id);
    task_slots[task_idle_slot]->frame->eflags |= TASK_IF;
    task_runtime_enabled = 1;
    return 1; /* kernel enables interrupts after this returns */
}

static void task_probe_worker(void *arg)
{
    (void)arg;
    task_probe_result = task_irq_register_probe() ? 1u : 2u;
}

/* Real timer test: neither root nor probe yields during the handshake.
   Root must preempt to the worker, then worker must preempt back to root.
   The assembly worker checks all seven GPRs, DF and IF after resumption. */
int task_runtime_self_test(void)
{
    if (!task_runtime_enabled || task_runtime_test_passed || task_current_slot)
        return 0;
    unsigned int flags = task_irq_save();
    if (!(flags & TASK_IF)) { task_irq_restore(flags); return 0; }
    task_probe_entered = task_probe_release = task_probe_result = 0;
    unsigned int before = task_preemptions, deferred = task_deferred_ticks;
    unsigned int id = task_create(task_probe_worker, 0);
    if (!id) { task_irq_restore(flags); return 0; }
    /* With a READY worker, prove a nested exclusion keeps root selected
       across an expired quantum, while hardware ticks still arrive. */
    task_preempt_disable();
    task_preempt_disable();
    task_irq_restore(flags);
    unsigned int locked_start = timer_ticks();
    while (timer_ticks() - locked_start < TASK_QUANTUM_TICKS + 1u) {}
    task_preempt_enable();
    int exclusion_ok = task_deferred_ticks != deferred &&
        task_preemptions == before && !task_probe_entered &&
        !task_yield() && !task_sleep_ticks(1);
    /* Keep the outer exclusion for one more tick. */
    locked_start = timer_ticks();
    while (timer_ticks() == locked_start) {}
    exclusion_ok = exclusion_ok && !task_probe_entered &&
        task_preemptions == before;
    task_preempt_enable();
    if (!exclusion_ok) return 0;
    unsigned int deadline = timer_deadline_after_ms(2000);
    while (!task_probe_entered)
        if (timer_deadline_reached(timer_ticks(), deadline)) return 0;
    task_probe_release = 1;
    while (task_get_state(id) != TASK_ZOMBIE)
        if (timer_deadline_reached(timer_ticks(), deadline)) return 0;
    if (task_probe_result != 1u || task_preemptions - before < 2u ||
        !task_reap(id)) return 0;

    /* Sole normal task sleeps; only idle may execute until its deadline. */
    unsigned int ticks = timer_ticks(), idle = task_idle_ticks;
    if (!task_sleep_ticks(4) || timer_ticks() - ticks < 4u ||
        task_idle_ticks == idle) return 0;

    task_runtime_test_passed = 1;
    return task_validate();
}

static void task_demo_worker(void *arg)
{
    volatile unsigned int *counter = arg;
    for (;;) {
        if (sync_mutex_lock(&task_demo_mutex, TASK_WAIT_FOREVER) != TASK_WAIT_OK)
            interrupts_panic("Demo mutex lock failed");
        /* CPU-bound burst longer than one quantum, no voluntary yield.
           Deliberately hold the mutex over a short sleep to create contention. */
        unsigned int deadline = timer_ticks() + TASK_QUANTUM_TICKS + 1u;
        while (!timer_deadline_reached(timer_ticks(), deadline)) {}
        if (!task_sleep_ticks(2)) interrupts_panic("Demo critical sleep failed");
        ++*counter;
        if (!sync_mutex_unlock(&task_demo_mutex))
            interrupts_panic("Demo mutex unlock failed");
        if (!task_sleep_ticks(3))
            interrupts_panic("Demo sleep failed");
    }
}

int task_demo_start(void)
{
    if (task_demo_started || !task_runtime_test_passed || task_current_slot)
        return 0;
    sync_mutex_initialize(&task_demo_mutex);
    if (!task_create(task_demo_worker, (void *)&task_demo_a) ||
        !task_create(task_demo_worker, (void *)&task_demo_b))
        return 0;
    task_demo_started = 1;
    return 1;
}

static void task_guard_writer(void *arg)
{
    (void)arg;
    unsigned int guard = task_guard_address(task_current_slot);
    /* Deliberate supervisor write to the first worker slot's unmapped guard. */
    __asm__ volatile ("movl $0xBAD0BAD0,(%0)" : : "r"((task_word)guard) : "memory");
    interrupts_panic("Guard page write unexpectedly succeeded");
}

void task_run_guard_test(void)
{
    if (!task_create(task_guard_writer, 0) || !task_yield())
        interrupts_panic("Could not launch guard page test");
    interrupts_panic("Guard page test unexpectedly returned");
}
