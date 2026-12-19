#include "keyboard.h"
#include "terminal.h"

#define KEYBOARD_DATA_PORT   0x60
#define KEYBOARD_STATUS_PORT 0x64

static int shift_pressed = 0;
static int caps_lock = 0;
static int num_lock = 0;

static inline unsigned char inb(unsigned short port)
{
    unsigned char value;

    __asm__ volatile (
        "inb %1, %0"
        : "=a"(value)
        : "Nd"(port)
    );

    return value;
}

static inline void outb(unsigned short port, unsigned char value)
{
    __asm__ volatile (
        "outb %0, %1"
        :
        : "a"(value), "Nd"(port)
    );
}

static void keyboard_set_num_lock_led(int enabled)
{
    while (inb(KEYBOARD_STATUS_PORT) & 0x02)
    {
    }

    outb(KEYBOARD_DATA_PORT, 0xED);

    while (!(inb(KEYBOARD_STATUS_PORT) & 0x01))
    {
    }

    inb(KEYBOARD_DATA_PORT);

    while (inb(KEYBOARD_STATUS_PORT) & 0x02)
    {
    }

    outb(KEYBOARD_DATA_PORT, enabled ? 0x02 : 0x00);
}

void keyboard_initialize(void)
{
    shift_pressed = 0;
    caps_lock = 0;
    num_lock = 0;
}

char keyboard_getchar(void)
{
    unsigned char scancode;

    while (1)
    {
        /* Wait for keyboard data */
        if (!(inb(KEYBOARD_STATUS_PORT) & 0x01))
        {
            continue;
        }

        scancode = inb(KEYBOARD_DATA_PORT);

        /* Ignore key releases */
        if (scancode & 0x80)
        {
            if (scancode == 0xAA || scancode == 0xB6)
            {
                shift_pressed = 0;
            }

            continue;
        }

        /* Shift */
        if (scancode == 0x2A || scancode == 0x36)
        {
            shift_pressed = 1;
            continue;
        }

        /* Caps Lock */
        if (scancode == 0x3A)
        {
            caps_lock = !caps_lock;
            continue;
        }

        /* Num Lock */
        if (scancode == 0x45)
        {
            num_lock = !num_lock;
            keyboard_set_num_lock_led(num_lock);
            continue;
        }

        /* Backspace */
        if (scancode == 0x0E)
        {
            terminal_backspace();
            continue;
        }

        /* Tab */
        if (scancode == 0x0F)
        {
            terminal_tab();
            continue;
        }

        switch (scancode)
        {
            /* Letters */
            case 0x1E: return (shift_pressed ^ caps_lock) ? 'A' : 'a';
            case 0x30: return (shift_pressed ^ caps_lock) ? 'B' : 'b';
            case 0x2E: return (shift_pressed ^ caps_lock) ? 'C' : 'c';
            case 0x20: return (shift_pressed ^ caps_lock) ? 'D' : 'd';
            case 0x12: return (shift_pressed ^ caps_lock) ? 'E' : 'e';
            case 0x21: return (shift_pressed ^ caps_lock) ? 'F' : 'f';
            case 0x22: return (shift_pressed ^ caps_lock) ? 'G' : 'g';
            case 0x23: return (shift_pressed ^ caps_lock) ? 'H' : 'h';
            case 0x17: return (shift_pressed ^ caps_lock) ? 'I' : 'i';
            case 0x24: return (shift_pressed ^ caps_lock) ? 'J' : 'j';
            case 0x25: return (shift_pressed ^ caps_lock) ? 'K' : 'k';
            case 0x26: return (shift_pressed ^ caps_lock) ? 'L' : 'l';
            case 0x32: return (shift_pressed ^ caps_lock) ? 'M' : 'm';
            case 0x31: return (shift_pressed ^ caps_lock) ? 'N' : 'n';
            case 0x18: return (shift_pressed ^ caps_lock) ? 'O' : 'o';
            case 0x19: return (shift_pressed ^ caps_lock) ? 'P' : 'p';
            case 0x10: return (shift_pressed ^ caps_lock) ? 'Q' : 'q';
            case 0x13: return (shift_pressed ^ caps_lock) ? 'R' : 'r';
            case 0x1F: return (shift_pressed ^ caps_lock) ? 'S' : 's';
            case 0x14: return (shift_pressed ^ caps_lock) ? 'T' : 't';
            case 0x16: return (shift_pressed ^ caps_lock) ? 'U' : 'u';
            case 0x2F: return (shift_pressed ^ caps_lock) ? 'V' : 'v';
            case 0x11: return (shift_pressed ^ caps_lock) ? 'W' : 'w';
            case 0x2D: return (shift_pressed ^ caps_lock) ? 'X' : 'x';
            case 0x15: return (shift_pressed ^ caps_lock) ? 'Y' : 'y';
            case 0x2C: return (shift_pressed ^ caps_lock) ? 'Z' : 'z';

            /* Number row */
            case 0x02: return shift_pressed ? '!' : '1';
            case 0x03: return shift_pressed ? '@' : '2';
            case 0x04: return shift_pressed ? '#' : '3';
            case 0x05: return shift_pressed ? '$' : '4';
            case 0x06: return shift_pressed ? '%' : '5';
            case 0x07: return shift_pressed ? '^' : '6';
            case 0x08: return shift_pressed ? '&' : '7';
            case 0x09: return shift_pressed ? '*' : '8';
            case 0x0A: return shift_pressed ? '(' : '9';
            case 0x0B: return shift_pressed ? ')' : '0';

            /* Symbols */
            case 0x29: return shift_pressed ? '~' : '`';
            case 0x0C: return shift_pressed ? '_' : '-';
            case 0x0D: return shift_pressed ? '+' : '=';
            case 0x1A: return shift_pressed ? '{' : '[';
            case 0x1B: return shift_pressed ? '}' : ']';
            case 0x2B: return shift_pressed ? '|' : '\\';
            case 0x27: return shift_pressed ? ':' : ';';
            case 0x28: return shift_pressed ? '"' : '\'';
            case 0x33: return shift_pressed ? '<' : ',';
            case 0x34: return shift_pressed ? '>' : '.';
            case 0x35: return shift_pressed ? '?' : '/';

            /* Numpad */
            case 0x52: return num_lock ? '0' : 0;
            case 0x4F: return num_lock ? '1' : 0;
            case 0x50: return num_lock ? '2' : 0;
            case 0x51: return num_lock ? '3' : 0;
            case 0x4B: return num_lock ? '4' : 0;
            case 0x4C: return num_lock ? '5' : 0;
            case 0x4D: return num_lock ? '6' : 0;
            case 0x47: return num_lock ? '7' : 0;
            case 0x48: return num_lock ? '8' : 0;
            case 0x49: return num_lock ? '9' : 0;
            case 0x53: return num_lock ? '.' : 0;

            /* Numpad operators */
            case 0x37: return '*';
            case 0x4A: return '-';
            case 0x4E: return '+';

            /* Space */
            case 0x39:
                return ' ';

            /* Enter */
            case 0x1C:
                return '\n';

            default:
                break;
        }
    }
}
