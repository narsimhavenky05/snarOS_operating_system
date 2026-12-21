#include "task.h"
#include "heap.h"
#include "pmm.h"
#include "interrupts.h"

#define TASK_IF 0x200u
#define TASK_CANARY 0x5354414Bu
#define TASK_LOW_PAD 16u
#define TASK_ROOT_LOW 0x80000u
#define TASK_ROOT_TOP 0x90000u

typedef __UINTPTR_TYPE__ task_word;
#ifdef SNAROS_TASK_HOST
/* Hosted x86-64 analogue: real separate stacks, SysV AMD64 callee-saved
   registers, and simulated IF. The kernel build always uses i386. */
#define TASK_REG_WORDS 6u
extern unsigned int task_test_irq_save(void);
extern void task_test_irq_restore(unsigned int);
extern void task_test_root_bounds(task_word *, task_word *);
#else
#define TASK_REG_WORDS 4u
_Static_assert(sizeof(task_word) == 4, "i386 task context must be 32-bit");
#endif
#define TASK_FRAME_WORDS (TASK_REG_WORDS + 2u) /* registers, EIP, fake return */

typedef struct {
    unsigned int id;
    task_state state;
    task_word sp, low, top;
    task_entry entry;
    void *arg;
    unsigned int initial_if;
} task_control_block;

static task_control_block root_task;
static task_control_block *task_slots[TASK_MAX_TASKS];
static unsigned int task_current_slot, task_next_id, task_initialized;
static unsigned int task_switch_count, task_test_passed;
static unsigned int task_demo_started, task_demo_a, task_demo_b;

extern void task_context_switch(task_word *save_sp, task_word load_sp);
extern int task_register_probe(void);

static unsigned int task_irq_save(void)
{
#ifdef SNAROS_TASK_HOST
    return task_test_irq_save();
#else
    unsigned int flags;
    __asm__ volatile ("pushfl; popl %0; cli" : "=r"(flags) : : "memory", "cc");
    return flags & TASK_IF;
#endif
}

static void task_irq_restore(unsigned int flags)
{
#ifdef SNAROS_TASK_HOST
    task_test_irq_restore(flags & TASK_IF);
#else
    if (flags & TASK_IF) __asm__ volatile ("sti" ::: "memory");
    else __asm__ volatile ("cli" ::: "memory");
#endif
}

static task_word task_read_sp(void)
{
    task_word sp;
#ifdef SNAROS_TASK_HOST
    __asm__ volatile ("mov %%rsp, %0" : "=r"(sp));
#else
    __asm__ volatile ("mov %%esp, %0" : "=r"(sp));
#endif
    return sp;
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

/* All stack addresses are in a dedicated VMM region with a missing lower
   guard. The canary is a second diagnostic, not a memory safety guarantee. */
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
    task_word minimum = t->low + (slot ? TASK_LOW_PAD : 0u);
    if (slot == task_current_slot) {
        task_word sp = task_read_sp();
        return sp >= minimum && sp < t->top;
    }
    /* On suspended stacks we must be able to pop the saved registers+EIP. */
    return t->sp >= minimum &&
           t->sp <= t->top - (TASK_REG_WORDS + 1u) * sizeof(task_word) &&
           !(t->sp & (sizeof(task_word) - 1u));
}

int task_validate(void)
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
        } else if (t->state != TASK_READY && t->state != TASK_ZOMBIE) {
            return 0;
        }
        if ((slot == 0 && t->state == TASK_ZOMBIE) ||
            (slot && (!t->id || !t->entry)) || !task_stack_valid(slot, t))
            return 0;
        for (unsigned int j = 0; j < slot; ++j)
            if (task_slots[j] && task_slots[j]->id == t->id) return 0;
    }
    return running == 1u;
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
#ifdef SNAROS_TASK_HOST
    task_test_root_bounds(&root_task.low, &root_task.top);
#else
    root_task.low = TASK_ROOT_LOW;
    root_task.top = TASK_ROOT_TOP;
#endif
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
    /* Entry starts with IF disabled during the switch. Restore the flag
       captured at creation, not the previous task's interrupt state. */
    task_irq_restore(t->initial_if);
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
    if (!task_initialized || !entry || !task_next_id) {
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
    t->initial_if = flags;
    /* New task: synthetic callee-saved register frame then return address,
       then dummy return. ABI entry stack is top-word, i.e. top-4 on i386,
       which is the alignment of an ordinary C function call. */
    task_word *frame = (task_word *)(t->top - TASK_FRAME_WORDS * sizeof(task_word));
    for (unsigned int i = 0; i < TASK_REG_WORDS; ++i) frame[i] = 0;
    frame[TASK_REG_WORDS] = (task_word)task_bootstrap;
    frame[TASK_REG_WORDS + 1u] = 0;
    t->sp = (task_word)frame;
    task_slots[slot] = t;
    if (!task_validate()) interrupts_panic("Constructed task context invalid");
    task_irq_restore(flags);
    return t->id;
}

static unsigned int task_next_ready(void)
{
    for (unsigned int i = 1; i < TASK_MAX_TASKS; ++i) {
        unsigned int slot = (task_current_slot + i) % TASK_MAX_TASKS;
        if (task_slots[slot] && task_slots[slot]->state == TASK_READY)
            return slot;
    }
    return TASK_MAX_TASKS;
}

/* IF is clear, and both states are committed before touching ESP.
   When this invocation returns, the old task has been selected again. */
static void task_switch_to(unsigned int next)
{
    unsigned int old = task_current_slot;
    task_control_block *from = task_slots[old], *to = task_slots[next];
    to->state = TASK_RUNNING;
    task_current_slot = next;
    ++task_switch_count;
    task_context_switch(&from->sp, to->sp);
    if (task_current_slot != old || from->state != TASK_RUNNING ||
        !task_validate())
        interrupts_panic("Task context restore invariant failed");
}

int task_yield(void)
{
    unsigned int flags = task_irq_save();
    if (!task_initialized) { task_irq_restore(flags); return 0; }
    if (!task_validate()) interrupts_panic("Task list or stack corrupt");
    unsigned int next = task_next_ready();
    if (next == TASK_MAX_TASKS) {
        task_irq_restore(flags);
        return 0;
    }
    task_slots[task_current_slot]->state = TASK_READY;
    task_switch_to(next);
    /* Return to our own stack; local flags belong to our continuation. */
    task_irq_restore(flags);
    return 1;
}

__attribute__((noreturn)) void task_exit(void)
{
    (void)task_irq_save();
    if (!task_initialized || task_current_slot == 0 || !task_validate())
        interrupts_panic("Invalid task exit");
    unsigned int next = task_next_ready();
    if (next == TASK_MAX_TASKS) interrupts_panic("No runnable return task");
    task_slots[task_current_slot]->state = TASK_ZOMBIE;
    /* Do not reclaim current stack while running on it. Root reaps later. */
    task_switch_to(next);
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
    if (slot == TASK_MAX_TASKS || task_slots[slot]->state != TASK_ZOMBIE) {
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
    if (!task_initialized) return TASK_UNKNOWN;
    unsigned int slot = task_find_slot(id);
    return slot == TASK_MAX_TASKS ? TASK_UNKNOWN : task_slots[slot]->state;
}

int task_get_stats(task_stats *out)
{
    if (!out || !task_initialized) return 0;
    task_stats s = {0};
    s.current_id = task_current_id();
    s.switches = task_switch_count;
    s.demo_a = task_demo_a;
    s.demo_b = task_demo_b;
    s.self_test_ok = (int)task_test_passed;
    for (unsigned int i = 0; i < TASK_MAX_TASKS; ++i) {
        const task_control_block *t = task_slots[i];
        if (!t) continue;
        if (t->state == TASK_ZOMBIE) ++s.zombies;
        else {
            ++s.active;
            if (t->state == TASK_READY) ++s.ready;
        }
    }
    *out = s;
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

static void task_demo_worker(void *arg)
{
    unsigned int *counter = arg;
    for (;;) {
        ++*counter;
        (void)task_yield();
    }
}

int task_demo_start(void)
{
    if (task_demo_started || !task_test_passed || task_current_slot != 0)
        return 0;
    if (!task_create(task_demo_worker, &task_demo_a) ||
        !task_create(task_demo_worker, &task_demo_b))
        return 0; /* caller panics; no attempt to continue with partial demo */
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
