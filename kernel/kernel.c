#include "terminal.h"
#include "keyboard.h"
#include "input.h"
#include "interrupts.h"
#include "pic.h"
#include "timer.h"

#define REFRESH_MS 250u

void kernel_main(void)
{
    terminal_initialize();
    interrupts_initialize();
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

    input_initialize();
    interrupts_enable();

    unsigned int refresh = timer_deadline_after_ms(REFRESH_MS);
    for (;;) {
        key_event event;
        if (keyboard_wait_event(&event, refresh))
            input_handle_event(event);

        if (timer_deadline_reached(timer_ticks(), refresh)) {
            input_refresh_metrics();
            refresh = timer_deadline_after_ms(REFRESH_MS);
        }
    }
}
