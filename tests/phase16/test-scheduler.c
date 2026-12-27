#define _GNU_SOURCE
#define SNAROS_TEST
#define SNAROS_SCHED_TEST
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "../../kernel/pmm.c"
#include "../../arch/i686/vmm.c"
#include "../../kernel/heap.c"
#include "../../kernel/timer.c"
#include "../../kernel/task.c"
#include "../../kernel/sync.c"
#include "vmm-mock.h"

/* This executes the actual C scheduling and allocator state machine.
   Real i386 IRET, IRQs and hardware flags are deliberately NOT simulated
   as successful CPU context execution. Test code supplies real frame data. */
static unsigned int simulated_if;
static interrupt_frame *current_frame;
unsigned int task_test_irq_save(void) {
    unsigned int old = simulated_if; simulated_if = 0; return old;
}
void task_test_irq_restore(unsigned int f) { simulated_if = f; }
task_word task_test_read_sp(void) {
    return task_slots[task_current_slot]->low + 1024u;
}
void task_test_trap(void) { abort(); } /* executing actual int requires QEMU */
int task_register_probe(void) { abort(); }
int task_irq_register_probe(void) { abort(); }
unsigned char io_in8(unsigned short p) { (void)p; return 0; }
void io_out8(unsigned short p, unsigned char v) { (void)p; (void)v; }
__attribute__((noreturn)) void interrupts_panic(const char *why) {
    fprintf(stderr, "Unexpected panic: %s\n", why); abort();
}
static void worker(void *p) { (void)p; }

static void tick(void) {
    assert(!simulated_if);
    timer_irq_handler();
    current_frame = task_schedule_tick(current_frame);
    assert(task_validate());
    assert(task_slots[task_current_slot]->state == TASK_RUNNING);
}
static void trap(void) {
    current_frame = task_schedule_trap(current_frame);
    assert(task_validate());
}
static void sleep_current(unsigned int n) {
    task_control_block *t = task_slots[task_current_slot];
    t->wake_tick = timer_ticks() + n;
    t->state = TASK_SLEEPING;
    ++task_sleeps;
    trap();
}
int main(void) {
    const boot_memory_map map = {
        .magic = BOOT_MAP_MAGIC, .count = 1,
        .ranges = {{0x100000, 0x200000, 1, 1}}
    };
    assert(mmap((void *)TASK_ROOT_LOW, TASK_ROOT_TOP-TASK_ROOT_LOW,
                PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,
                -1, 0) == (void *)TASK_ROOT_LOW);
    assert(pmm_initialize(&map) && vmm_initialize() && heap_initialize());
    assert(task_initialize());
    assert(!preempt_depth);
    unsigned int boot_id = task_create(worker, NULL);
    unsigned int boot_slot = task_find_slot(boot_id);
    assert(boot_slot == 1 && task_slots[boot_slot]->frame->eflags == 2);
    assert((task_word)task_slots[boot_slot]->frame + sizeof(interrupt_frame) ==
           task_slots[boot_slot]->top - 4);
    current_frame = (interrupt_frame *)(TASK_ROOT_TOP - 128);
    *current_frame = (interrupt_frame){.cs=8,.eflags=2};
    trap(); assert(task_current_slot == boot_slot);
    task_slots[boot_slot]->state = TASK_ZOMBIE;
    trap(); assert(task_current_slot == 0 && task_reap(boot_id));
    assert(heap_trim() && pmm_free_frames() == pmm_total_frames());
    /* Prior boot test is simulated by the fixture, not claimed as executed. */
    task_test_passed = 1;
    timer_initialize();
    assert(task_runtime_start());
    assert(task_idle_slot == 1 && task_slots[task_idle_slot]->frame->eflags == 0x202);
    unsigned int a = task_create(worker, NULL), b = task_create(worker, NULL);
    unsigned int sa = task_find_slot(a), sb = task_find_slot(b);
    assert(sa == 2 && sb == 3 && task_slots[sa]->frame->eflags == 0x202);
    assert(task_validate() && !task_reap(a) && !task_reap(task_slots[1]->id));

    /* 3 ticks per quantum; root -> A -> B -> root. */
    for (unsigned int i=0;i<2;i++) { tick(); assert(task_current_slot==0); }
    tick(); assert(task_current_slot==sa);
    for (unsigned int i=0;i<3;i++) tick();
    assert(task_current_slot==sb);
    for (unsigned int i=0;i<3;i++) tick();
    assert(task_current_slot==0 && task_preemptions==3);
    assert(root_task.cpu_ticks==3 && task_slots[sa]->cpu_ticks==3 &&
           task_slots[sb]->cpu_ticks==3 && task_total_ticks==9);

    /* Nestable foreground exclusion. Still receives timer ticks. */
    task_preempt_disable(); task_preempt_disable();
    for (unsigned int i=0;i<6;i++) { tick(); assert(task_current_slot==0); }
    assert(task_deferred_ticks==4 && !task_yield());
    task_preempt_enable();
    tick(); assert(task_current_slot==0);
    task_preempt_enable();
    tick(); assert(task_current_slot==sa);

    /* A, B and root all sleep; choose only idle, wake at exact tick. */
    sleep_current(7); assert(task_current_slot==sb);
    sleep_current(7); assert(task_current_slot==0);
    sleep_current(7); assert(task_current_slot==task_idle_slot);
    for (unsigned int i=0;i<6;i++) { tick(); assert(task_current_slot==task_idle_slot); }
    tick();
    assert(task_wakeups==3 && task_idle_ticks==7 && task_current_slot!=task_idle_slot);
    assert(task_slots[0]->state!=TASK_SLEEPING && task_slots[sa]->state!=TASK_SLEEPING &&
           task_slots[sb]->state!=TASK_SLEEPING);

    /* Reap only zombies from root and verify exact worker frame release. */
    while (task_current_slot!=0) trap();
    unsigned int before=pmm_free_frames();
    task_slots[sa]->state=TASK_ZOMBIE;
    task_slots[sb]->state=TASK_ZOMBIE;
    assert(task_reap(a) && task_reap(b) && pmm_free_frames()==before+8);
    assert(task_get_state(a)==TASK_UNKNOWN);
    assert(!task_reap(a));
    unsigned int c=task_create(worker,NULL);
    assert(c!=a && task_find_slot(c)==sa);
    task_slots[sa]->state=TASK_ZOMBIE;
    assert(task_reap(c));

    /* Deadline wrapping from UINT32_MAX to zero while idle. */
    tick_count=0xFFFFFFFEu;
    sleep_current(3);
    assert(task_current_slot==task_idle_slot);
    tick(); assert(task_current_slot==task_idle_slot && timer_ticks()==0xFFFFFFFFu);
    tick(); assert(task_current_slot==task_idle_slot && timer_ticks()==0);
    tick(); assert(task_current_slot==0 && timer_ticks()==1);

    /* Stats snapshot, capacity, stack guard/canary, allocator nesting. */
    task_stats stats;
    assert(task_get_stats(&stats) && stats.active==1 && stats.ready==0 &&
           stats.sleeping==0 && stats.zombies==0 && stats.wakeups==4);
    unsigned int ids[TASK_MAX_TASKS];
    for(unsigned int i=0;i<TASK_MAX_TASKS-2;i++) {
        ids[i]=task_create(worker,NULL); assert(ids[i]);
    }
    assert(!task_create(worker,NULL));
    for(unsigned int i=0;i<TASK_MAX_TASKS-2;i++) {
        unsigned int slot=task_find_slot(ids[i]), pa;
        assert(!vmm_translate(task_guard_address(slot), &pa));
        assert(task_stack_valid(slot,task_slots[slot]));
        task_slots[slot]->state=TASK_ZOMBIE;
        assert(task_reap(ids[i]));
    }
    assert(task_validate() && !preempt_depth && heap_validate());
    puts("PASS: real C scheduler frame selection, 3-tick RR, nested exclusion, timed sleep, idle, wrap, reaping, capacity, guard and allocator nesting.");
    return 0;
}
