#include "terminal.h"
#include "keyboard.h"

void kernel_main(void)
{
    terminal_initialize();
    keyboard_initialize();

    terminal_write("Welcome to snarOS!\n");
    terminal_write("Keyboard driver initialized.\n");
    terminal_write("Type something: ");

    while (1)
    {
        char c = keyboard_getchar();
        terminal_putchar(c);
    }
}
