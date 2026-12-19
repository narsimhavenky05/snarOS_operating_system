#include "terminal.h"
#include "keyboard.h"
#include "input.h"
#include "interrupts.h"

void kernel_main(void)
{
    terminal_initialize();
    interrupts_initialize();
    interrupts_run_configured_test();
    keyboard_initialize();
    input_initialize();

    for (;;) input_handle_event(keyboard_read_event());
}
