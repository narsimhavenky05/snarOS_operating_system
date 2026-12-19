#include "terminal.h"
#include "keyboard.h"
#include "input.h"

void kernel_main(void)
{
    terminal_initialize();
    keyboard_initialize();
    input_initialize();

    for (;;) input_handle_event(keyboard_read_event());
}
