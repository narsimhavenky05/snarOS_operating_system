#include "terminal.h"
#include "keyboard.h"
#include "input.h"
#include "interrupts.h"
#include "pic.h"

void kernel_main(void)
{
    terminal_initialize();
    interrupts_initialize();
    interrupts_run_configured_test();
    pic_initialize();
    keyboard_initialize();

    if (!keyboard_enable_irq())
        interrupts_panic("PS/2 controller IRQ1 configuration failed");

    pic_unmask_irq(1);
    if (pic_get_mask() != 0xFFFDu)
        interrupts_panic("Unexpected PIC interrupt mask");

    input_initialize();
    interrupts_enable();

    for (;;) input_handle_event(keyboard_read_event());
}
