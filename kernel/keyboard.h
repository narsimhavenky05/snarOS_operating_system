#ifndef SNAROS_KEYBOARD_H
#define SNAROS_KEYBOARD_H

typedef enum {
    KEY_UNKNOWN = 0, KEY_CHAR, KEY_ESCAPE, KEY_ENTER, KEY_BACKSPACE,
    KEY_TAB, KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_HOME, KEY_END,
    KEY_INSERT, KEY_DELETE, KEY_PAGE_UP, KEY_PAGE_DOWN, KEY_KP_CENTER,
    KEY_LSHIFT, KEY_RSHIFT, KEY_LCTRL, KEY_RCTRL, KEY_LALT, KEY_RALT,
    KEY_CAPS_LOCK, KEY_NUM_LOCK, KEY_SCROLL_LOCK, KEY_PRINT_SCREEN,
    KEY_PAUSE, KEY_LMETA, KEY_RMETA, KEY_MENU,
    KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6,
    KEY_F7, KEY_F8, KEY_F9, KEY_F10, KEY_F11, KEY_F12
} key_code;

enum {
    MOD_LSHIFT = 1, MOD_RSHIFT = 2,
    MOD_LCTRL = 4, MOD_RCTRL = 8,
    MOD_LALT = 16, MOD_RALT = 32,
    MOD_CAPS = 64, MOD_NUM = 128, MOD_SCROLL = 256,
    MOD_SHIFT = MOD_LSHIFT | MOD_RSHIFT,
    MOD_CTRL = MOD_LCTRL | MOD_RCTRL,
    MOD_ALT = MOD_LALT | MOD_RALT
};

typedef struct {
    key_code key;
    unsigned char ascii;
    unsigned char scancode;
    unsigned char extended;
    unsigned char pressed;
    unsigned short modifiers;
} key_event;

void keyboard_initialize(void);
/* Configure the existing QEMU PS/2 controller with CPU/PIC IRQs masked. */
int keyboard_enable_irq(void);
void keyboard_irq_handler(void);
unsigned int keyboard_irq_count(void);
unsigned int keyboard_events_dropped(void);
/* Foreground-only wait with IRQ0 and IRQ1 enabled.
 * Single foreground consumer. Blocks task on IRQ1 wait queue.
 * Returns 1 for an event, 0 on deadline or invalid context. */
int keyboard_wait_event(key_event *event, unsigned int deadline);

/* Pure decoder: returns 1 when a complete key event was produced. */
int keyboard_decode_byte(unsigned char byte, key_event *event);

#endif
