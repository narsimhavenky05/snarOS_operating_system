#define _GNU_SOURCE
#define SNAROS_TEST
#define SNAROS_SCHED_TEST
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <ucontext.h>
#include "../../kernel/pmm.c"
#include "../../arch/i686/vmm.c"
#include "../../kernel/heap.c"
#include "../../kernel/timer.c"
#include "../../kernel/task.c"
#include "../../kernel/sync.c"
#include "../../kernel/keyboard.c"
#include "vmm-mock.h"

/* Execute the real C synchronization APIs and scheduling state machine.
   Host ucontext stacks implement cooperative continuations; the model
   supplies normalized i386 frames and synthetic PIT/PS2 IRQ events.
   This is not a hardware IRETD or preemption test. */
static unsigned int fake_if;
static ucontext_t contexts[TASK_MAX_TASKS];
static unsigned int context_generation[TASK_MAX_TASKS];
static unsigned char host_stacks[TASK_MAX_TASKS][65536] __attribute__((aligned(16)));
static interrupt_frame *current_frame;
static unsigned char fake_status, fake_data;
static unsigned int host_ticks;

unsigned int task_test_irq_save(void) {
    unsigned int old=fake_if; fake_if=0; return old;
}
void task_test_irq_restore(unsigned int f) { fake_if=f; }
task_word task_test_read_sp(void) {
    return task_slots[task_current_slot]->low + 1024u;
}
int task_register_probe(void) { abort(); }
int task_irq_register_probe(void) { abort(); }
unsigned char io_in8(unsigned short port) {
    if (port == STATUS_PORT) return fake_status;
    if (port == DATA_PORT) { fake_status=0; return fake_data; }
    return 0;
}
void io_out8(unsigned short port, unsigned char value) { (void)port; (void)value; }
__attribute__((noreturn)) void interrupts_panic(const char *why) {
    fprintf(stderr,"Unexpected panic: %s\n",why); abort();
}

static void host_tick(void);
static void host_entry(int slot) {
    assert(task_current_slot==(unsigned int)slot);
    if ((unsigned int)slot == task_idle_slot)
        for (;;) host_tick();
    task_control_block *t=task_slots[slot];
    assert(fake_if & TASK_IF);
    t->entry(t->arg);
    task_exit();
}

static void host_switch(unsigned int old, interrupt_frame *next_frame) {
    unsigned int next=task_current_slot;
    current_frame=next_frame;
    fake_if=next_frame->eflags & TASK_IF;
    if (old == next) return;
    if (next && context_generation[next]!=task_slots[next]->id) {
        assert(getcontext(&contexts[next])==0);
        contexts[next].uc_stack.ss_sp=host_stacks[next];
        contexts[next].uc_stack.ss_size=sizeof host_stacks[next];
        contexts[next].uc_link=NULL;
        context_generation[next]=task_slots[next]->id;
        makecontext(&contexts[next],(void (*)(void))host_entry,1,(int)next);
    }
    assert(task_validate());
    assert(swapcontext(&contexts[old], &contexts[next])==0);
    assert(task_current_slot==old);
}

void task_test_trap(void) {
    assert(!fake_if);
    unsigned int old=task_current_slot;
    current_frame->eflags=2;
    host_switch(old,task_schedule_trap(current_frame));
    assert(!fake_if); /* software scheduling always resumes the IRQ-off wait */
}

static void host_tick(void) {
    assert(fake_if & TASK_IF);
    assert(++host_ticks < 10000);
    unsigned int old=task_current_slot;
    current_frame->eflags=0x202;
    fake_if=0;
    timer_irq_handler();
    host_switch(old,task_schedule_tick(current_frame));
    assert(fake_if & TASK_IF);
}

static sync_mutex extra_m;
static sync_semaphore extra_s;
static volatile task_wait_result results[TASK_MAX_TASKS];
static unsigned int extra_ids[TASK_MAX_TASKS];
static unsigned int order[TASK_MAX_TASKS], order_count;

static void timed_sem(void *arg) {
    unsigned int index=(unsigned int)(__UINTPTR_TYPE__)arg;
    results[index]=sync_semaphore_wait(&extra_s, index==0 ? 3u : TASK_WAIT_FOREVER);
    if (results[index]==TASK_WAIT_OK) order[order_count++]=index;
}
static void timed_mutex(void *arg) {
    unsigned int index=(unsigned int)(__UINTPTR_TYPE__)arg;
    results[index]=sync_mutex_lock(&extra_m,index==2 ? 3u : TASK_WAIT_FOREVER);
    if (results[index]==TASK_WAIT_OK) {
        order[order_count++]=index;
        assert(sync_mutex_unlock(&extra_m));
    }
}
static void clean_join(unsigned int id) {
    assert(sync_join_test(id));
    assert(fake_if & TASK_IF);
}

static void inject_key(void *arg) {
    (void)arg;
    assert(task_get_state(0)==TASK_BLOCKED && keyboard_waiters.count==1);
    unsigned int flags=task_irq_save();
    fake_status=1; fake_data=0x1E; /* A make */
    keyboard_irq_handler();
    assert(task_get_state(0)==TASK_READY && !keyboard_waiters.count);
    task_irq_restore(flags);
}

int main(void) {
    const boot_memory_map map={.magic=BOOT_MAP_MAGIC,.count=1,
                               .ranges={{0x100000,0x400000,1,1}}};
    assert(mmap((void *)TASK_ROOT_LOW,TASK_ROOT_TOP-TASK_ROOT_LOW,
                PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,
                -1,0)==(void *)TASK_ROOT_LOW);
    assert(pmm_initialize(&map) && vmm_initialize() && heap_initialize());
    assert(task_initialize());
    current_frame=(interrupt_frame *)(TASK_ROOT_TOP-128);
    *current_frame=(interrupt_frame){.cs=8,.eflags=2};
    task_test_passed=1; /* boot lifecycle/trap tests live in real QEMU */
    timer_initialize();
    assert(task_runtime_start());
    task_runtime_test_passed=1; /* original actual preemption probe requires QEMU */
    fake_if=TASK_IF;
    unsigned int frames_before=pmm_free_frames(), pages_before=vmm_allocated_pages();

    /* The same target boot self-test really suspends/resumes host C calls. */
    assert(sync_runtime_self_test());
    sync_stats ss; task_stats ts;
    assert(sync_get_stats(&ss) && ss.self_test_ok && ss.handoffs==3 &&
           ss.semaphore_grants==2 && ss.deadlocks==2 && ss.spin_acquires==2);
    assert(task_get_stats(&ts) && ts.timeouts==2 && ts.signals==5 &&
           ts.blocks==7 && !ts.blocked);
    assert(pmm_free_frames()==frames_before && vmm_allocated_pages()==pages_before);
    puts("PASS: full runtime sync test via host continuations (ownership, FIFO, timeouts, semaphore bounds, cycles, spin LIFO).");

    /* Finite wait deadline crosses wrap; a later post stores exactly one
       permit instead of waking a stale waiter. */
    assert(sync_semaphore_initialize(&extra_s,0,1));
    tick_count=0xFFFFFFFEu;
    unsigned int t=task_create(timed_sem,0);
    assert(sync_wait_state(t,TASK_BLOCKED));
    assert(extra_s.waiters.count==1);
    clean_join(t);
    assert(results[0]==TASK_WAIT_TIMEOUT && timer_ticks()<16u && !extra_s.waiters.count);
    assert(sync_semaphore_post(&extra_s) && extra_s.count==1 &&
           sync_semaphore_wait(&extra_s,0)==TASK_WAIT_OK &&
           sync_semaphore_wait(&extra_s,0)==TASK_WAIT_TIMEOUT);
    puts("PASS: timeout across tick wrap, no stale or duplicate grant.");

    /* Signal wins before deadline; no second timeout after dequeue. */
    assert(sync_semaphore_initialize(&extra_s,0,1));
    t=task_create(timed_sem,0);
    assert(sync_wait_state(t,TASK_BLOCKED));
    unsigned int before_to=task_timeouts;
    unsigned int f=task_irq_save();
    assert(sync_semaphore_post(&extra_s) && !extra_s.count && !fake_if);
    task_irq_restore(f);
    clean_join(t);
    assert(results[0]==TASK_WAIT_OK && task_timeouts==before_to);
    puts("PASS: simulated IRQ-context semaphore signal reserves one permit.");

    /* Remove a timed-out middle mutex waiter while other waiters stay FIFO.
       Direct ownership handoff prevents root barging ahead of the head. */
    sync_mutex_initialize(&extra_m);
    assert(sync_mutex_lock(&extra_m,0)==TASK_WAIT_OK);
    order_count=0;
    for (unsigned int i=1;i<=3;++i) {
        extra_ids[i]=task_create(timed_mutex,(void *)(__UINTPTR_TYPE__)i);
        assert(sync_wait_state(extra_ids[i],TASK_BLOCKED));
    }
    clean_join(extra_ids[2]);
    assert(results[2]==TASK_WAIT_TIMEOUT && extra_m.waiters.count==2);
    assert(extra_m.waiters.ids[0]==extra_ids[1] && extra_m.waiters.ids[1]==extra_ids[3]);
    assert(sync_mutex_unlock(&extra_m) && extra_m.owner==extra_ids[1] &&
           sync_mutex_lock(&extra_m,0)==TASK_WAIT_TIMEOUT);
    clean_join(extra_ids[1]); clean_join(extra_ids[3]);
    assert(order_count==2 && order[0]==1 && order[1]==3);
    puts("PASS: middle timeout removal, FIFO handoff and anti-barging.");

    /* Fill all seven runtime worker slots with blocked tasks; IRQ-style
       posts transfer one permit to each, count remains zero. */
    assert(sync_semaphore_initialize(&extra_s,0,1));
    unsigned int n=TASK_MAX_TASKS-2u;
    order_count=0;
    for (unsigned int i=1;i<=n;++i) {
        extra_ids[i]=task_create(timed_sem,(void *)(__UINTPTR_TYPE__)i);
        assert(extra_ids[i]);
    }
    for(unsigned int i=1;i<=n;++i) assert(sync_wait_state(extra_ids[i],TASK_BLOCKED));
    assert(!task_create(timed_sem,0) && extra_s.waiters.count==n);
    f=task_irq_save();
    for(unsigned int i=1;i<=n;++i) {
        assert(extra_s.waiters.ids[0]==extra_ids[i]);
        assert(sync_semaphore_post(&extra_s) && !extra_s.count);
    }
    task_irq_restore(f);
    for(unsigned int i=1;i<=n;++i) {
        clean_join(extra_ids[i]);
        assert(results[i]==TASK_WAIT_OK);
    }
    assert(order_count==n && !extra_s.waiters.count);
    puts("PASS: full bounded FIFO and one direct permit per waiter.");

    /* Keyboard waiter and IRQ producer use the same actual task wait queue.
       Isolate data path from LED readiness (existing device tests cover LED). */
    keyboard_initialize();
    led_dirty=0;
    t=task_create(inject_key,0);
    key_event event;
    assert(keyboard_wait_event(&event,timer_ticks()+10));
    assert(event.key==KEY_CHAR && event.ascii=='a' && event.pressed);
    clean_join(t);
    f=task_irq_save();
    fake_status=1; fake_data=0x9E;
    keyboard_irq_handler();
    fake_status=1; fake_data=0x30; /* B make before consumer runs */
    keyboard_irq_handler();
    task_irq_restore(f);
    unsigned int blocks=task_blocks;
    assert(keyboard_wait_event(&event,timer_ticks()+10) && !event.pressed);
    assert(keyboard_wait_event(&event,timer_ticks()+10) && event.ascii=='b');
    assert(task_blocks==blocks);
    assert(!keyboard_wait_event(&event,timer_ticks()+3) && !keyboard_waiters.count);
    puts("PASS: IRQ1 wakes blocked editor, queued-before-wait events are not lost, timed refresh.");
    assert(task_validate() && !preempt_depth && !sync_spin_depth && heap_validate());
    assert(pmm_free_frames()==frames_before && vmm_allocated_pages()==pages_before);
    puts("PASS: worker stacks/TCBs reaped without leaking PMM/VMM frames.");
    return 0;
}
