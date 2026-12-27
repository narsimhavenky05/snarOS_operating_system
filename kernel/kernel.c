#include "terminal.h"
#include "keyboard.h"
#include "input.h"
#include "interrupts.h"
#include "pic.h"
#include "timer.h"
#include "pmm.h"
#include "vmm.h"
#include "heap.h"
#include "task.h"
#include "sync.h"
#include "serial.h"

#define REFRESH_MS 250u
#define DIAGNOSTIC_MS 1000u

/* No keystrokes, only aggregate counters; one foreground writer. */
static void diagnostic_health(unsigned int events)
{
    task_stats stats;
    sync_stats sync;
    if (!task_get_stats(&stats) || !sync_get_stats(&sync))
        interrupts_panic("Could not read kernel health counters");
    if (!stats.runtime_test_ok || !sync.self_test_ok || stats.active != 3u)
        interrupts_panic("Kernel health invariants failed");
    serial_write("HEALTH ticks="); serial_uint(timer_ticks());
    serial_write(" a="); serial_uint(stats.demo_a);
    serial_write(" b="); serial_uint(stats.demo_b);
    serial_write(" irq1="); serial_uint(keyboard_irq_count());
    serial_write(" events="); serial_uint(events);
    serial_write(" switches="); serial_uint(stats.switches);
    serial_write(" preempt="); serial_uint(stats.preemptions);
    serial_write(" live="); serial_uint(stats.active);
    serial_write("\n");
}

void kernel_main(void)
{
    serial_initialize();
    serial_write("SNAROS P16 BOOT\n");
    terminal_initialize();
    interrupts_initialize();
    serial_write("CHECK IDT OK\n");
    const boot_memory_map *map = (const boot_memory_map *)BOOT_MAP_ADDRESS;
    if (!pmm_initialize(map))
        interrupts_panic("Invalid E820 memory map or no usable frames");
    if (!pmm_self_test())
        interrupts_panic("Physical memory allocator self-test failed");
    serial_write("CHECK PMM OK\n");
    if (!vmm_initialize())
        interrupts_panic("Failed to enable paging and supervisor write protection");
    if (!vmm_self_test())
        interrupts_panic("Virtual memory self-test failed");
    serial_write("CHECK VMM OK\n");
    if (!heap_initialize() || !heap_self_test())
        interrupts_panic("Kernel heap initialization or self-test failed");
    serial_write("CHECK HEAP OK\n");
    if (!task_initialize() || !task_self_test())
        interrupts_panic("Kernel task context or lifecycle self-test failed");
    serial_write("CHECK TASK OK\n");
    interrupts_run_configured_test();
    pic_initialize();
    keyboard_initialize();

    if (!keyboard_enable_irq())
        interrupts_panic("PS/2 controller IRQ1 configuration failed");

    timer_initialize();
    pic_unmask_irq(0);
    pic_unmask_irq(1);
    if (pic_get_mask() != 0xFFFCu)
        interrupts_panic("Unexpected PIC interrupt mask");

    serial_write("CHECK PIC PIT PS2 OK\n");
    if (!input_initialize())
        interrupts_panic("Cannot allocate editor buffer from kernel heap");
    if (!task_runtime_start())
        interrupts_panic("Cannot initialize scheduler idle task");
    interrupts_enable();
    if (!task_runtime_self_test())
        interrupts_panic("Timer preemption, sleep or exclusion test failed");
    serial_write("CHECK SCHED OK\n");
    if (!sync_runtime_self_test())
        interrupts_panic("Kernel synchronization self-test failed");
    serial_write("CHECK SYNC OK\n");
    if (!task_demo_start())
        interrupts_panic("Unable to create demonstration tasks");
    input_refresh_metrics();

    serial_write("SNAROS P16 READY\n");
    unsigned int events = 0;
    unsigned int diagnostic = timer_deadline_after_ms(DIAGNOSTIC_MS);
    unsigned int refresh = timer_deadline_after_ms(REFRESH_MS);
    for (;;) {
        /* IRQ1 publishes an event and wakes the blocked editor. The
           refresh deadline is the bounded fallback; no idle polling. */
        key_event event;
        if (keyboard_wait_event(&event, refresh)) {
            input_handle_event(event);
            ++events;
        }

        if (timer_deadline_reached(timer_ticks(), diagnostic)) {
            diagnostic_health(events);
            diagnostic = timer_deadline_after_ms(DIAGNOSTIC_MS);
        }

        if (timer_deadline_reached(timer_ticks(), refresh)) {
            input_refresh_metrics();
            refresh = timer_deadline_after_ms(REFRESH_MS);
        }
    }
}
