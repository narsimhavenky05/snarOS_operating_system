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

#define REFRESH_MS 250u

void kernel_main(void)
{
    terminal_initialize();
    interrupts_initialize();
    const boot_memory_map *map = (const boot_memory_map *)BOOT_MAP_ADDRESS;
    if (!pmm_initialize(map))
        interrupts_panic("Invalid E820 memory map or no usable frames");
    if (!pmm_self_test())
        interrupts_panic("Physical memory allocator self-test failed");
    if (!vmm_initialize())
        interrupts_panic("Failed to enable paging and supervisor write protection");
    if (!vmm_self_test())
        interrupts_panic("Virtual memory self-test failed");
    if (!heap_initialize() || !heap_self_test())
        interrupts_panic("Kernel heap initialization or self-test failed");
    if (!task_initialize() || !task_self_test())
        interrupts_panic("Kernel task context or lifecycle self-test failed");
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

    if (!input_initialize())
        interrupts_panic("Cannot allocate editor buffer from kernel heap");
    if (!task_runtime_start())
        interrupts_panic("Cannot initialize scheduler idle task");
    interrupts_enable();
    if (!task_runtime_self_test())
        interrupts_panic("Timer preemption, sleep or exclusion test failed");
    if (!task_demo_start())
        interrupts_panic("Unable to create demonstration tasks");
    input_refresh_metrics();

    unsigned int refresh = timer_deadline_after_ms(REFRESH_MS);
    for (;;) {
        /* IRQ1 produces events. Poll the queue without blocking inside
           keyboard_wait_event; sleep this TASK, not the whole CPU. */
        key_event event;
        if (keyboard_wait_event(&event, timer_ticks()))
            input_handle_event(event);
        else if (!task_sleep_ticks(1))
            interrupts_panic("Editor sleep failed");

        if (timer_deadline_reached(timer_ticks(), refresh)) {
            input_refresh_metrics();
            refresh = timer_deadline_after_ms(REFRESH_MS);
        }
    }
}
