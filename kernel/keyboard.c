#include "keyboard.h"
#include "io.h"
#include "timer.h"
#include "task.h"

#define DATA_PORT 0x60
#define STATUS_PORT 0x64
#define LED_TIMEOUT_MS 100u
#define CONTROLLER_BUDGET 100000u
#define QUEUE_SIZE 64u
#define QUEUE_MASK (QUEUE_SIZE - 1u)
_Static_assert((QUEUE_SIZE & QUEUE_MASK) == 0, "Queue size must be power of two");

static key_event event_queue[QUEUE_SIZE];
static volatile unsigned int queue_head, queue_tail;
static volatile unsigned int irq_count, dropped_count;
static task_wait_queue keyboard_waiters;

static const char normal[128] = {
    [0x02]='1',[0x03]='2',[0x04]='3',[0x05]='4',[0x06]='5',
    [0x07]='6',[0x08]='7',[0x09]='8',[0x0A]='9',[0x0B]='0',
    [0x0C]='-',[0x0D]='=',[0x10]='q',[0x11]='w',[0x12]='e',
    [0x13]='r',[0x14]='t',[0x15]='y',[0x16]='u',[0x17]='i',
    [0x18]='o',[0x19]='p',[0x1A]='[',[0x1B]=']',[0x1E]='a',
    [0x1F]='s',[0x20]='d',[0x21]='f',[0x22]='g',[0x23]='h',
    [0x24]='j',[0x25]='k',[0x26]='l',[0x27]=';',[0x28]='\'',
    [0x29]='`',[0x2B]='\\',[0x2C]='z',[0x2D]='x',[0x2E]='c',
    [0x2F]='v',[0x30]='b',[0x31]='n',[0x32]='m',[0x33]=',',
    [0x34]='.',[0x35]='/',[0x39]=' '
};

static const char shifted[128] = {
    [0x02]='!',[0x03]='@',[0x04]='#',[0x05]='$',[0x06]='%',
    [0x07]='^',[0x08]='&',[0x09]='*',[0x0A]='(',[0x0B]=')',
    [0x0C]='_',[0x0D]='+',[0x1A]='{',[0x1B]='}',[0x27]=':',
    [0x28]='"',[0x29]='~',[0x2B]='|',[0x33]='<',[0x34]='>',
    [0x35]='?'
};

static unsigned short modifiers;
static unsigned char down[256];
static unsigned char extended_prefix, pause_pos;
static unsigned char led_dirty, led_mask, led_retries;
static unsigned int led_deadline;

enum led_state {
    LED_IDLE, LED_SEND_COMMAND, LED_WAIT_COMMAND,
    LED_SEND_MASK, LED_WAIT_MASK
};

static enum led_state led_state;

static void led_step(enum led_state state)
{
    led_state = state;
    led_deadline = timer_deadline_after_ms(LED_TIMEOUT_MS);
}

static unsigned char desired_leds(void)
{
    return ((modifiers & MOD_SCROLL) ? 1 : 0)
         | ((modifiers & MOD_NUM) ? 2 : 0)
         | ((modifiers & MOD_CAPS) ? 4 : 0);
}

/* Non-blocking LED transaction: IRQ0 wakes the foreground for timeouts
 * and IRQ1 delivers ACKs. Each protocol step has a ~100 ms deadline. */
static void led_service(unsigned char status)
{
    if (led_state == LED_IDLE) {
        if (!led_dirty) return;
        led_dirty = 0;
        led_mask = desired_leds();
        led_retries = 0;
        led_step(LED_SEND_COMMAND);
    }

    if (timer_deadline_reached(timer_ticks(), led_deadline)) {
        led_state = LED_IDLE;
        return;
    }

    if (status & 3) return;

    if (led_state == LED_SEND_COMMAND) {
        io_out8(DATA_PORT, 0xED);
        led_step(LED_WAIT_COMMAND);
    } else if (led_state == LED_SEND_MASK) {
        io_out8(DATA_PORT, led_mask);
        led_step(LED_WAIT_MASK);
    }
}

static int led_response(unsigned char byte)
{
    if (byte != 0xFA && byte != 0xFE) return 0;

    if (led_state != LED_WAIT_COMMAND && led_state != LED_WAIT_MASK)
        return 1;

    if (byte == 0xFA) {
        if (led_state == LED_WAIT_COMMAND) {
            led_retries = 0;
            led_step(LED_SEND_MASK);
        } else {
            led_state = LED_IDLE;
        }
    } else if (led_retries < 2) {
        ++led_retries;
        led_step(led_state == LED_WAIT_COMMAND
                 ? LED_SEND_COMMAND : LED_SEND_MASK);
    } else {
        led_state = LED_IDLE;
    }
    return 1;
}

void keyboard_initialize(void)
{
    queue_head = queue_tail = irq_count = dropped_count = 0;
    keyboard_waiters = (task_wait_queue){0};
    modifiers = 0;
    extended_prefix = pause_pos = 0;
    for (unsigned i = 0; i < sizeof down; ++i) down[i] = 0;
    led_state = LED_IDLE;
    led_dirty = 1;
    led_deadline = led_retries = led_mask = 0;
}

static key_code navigation(unsigned char sc)
{
    switch (sc) {
    case 0x47: return KEY_HOME;
    case 0x48: return KEY_UP;
    case 0x49: return KEY_PAGE_UP;
    case 0x4B: return KEY_LEFT;
    case 0x4C: return KEY_KP_CENTER;
    case 0x4D: return KEY_RIGHT;
    case 0x4F: return KEY_END;
    case 0x50: return KEY_DOWN;
    case 0x51: return KEY_PAGE_DOWN;
    case 0x52: return KEY_INSERT;
    case 0x53: return KEY_DELETE;
    default: return KEY_UNKNOWN;
    }
}

static unsigned char keypad_digit(unsigned char sc)
{
    switch (sc) {
    case 0x47: return '7'; case 0x48: return '8';
    case 0x49: return '9'; case 0x4B: return '4';
    case 0x4C: return '5'; case 0x4D: return '6';
    case 0x4F: return '1'; case 0x50: return '2';
    case 0x51: return '3'; case 0x52: return '0';
    case 0x53: return '.';
    default: return 0;
    }
}

static void modifier(unsigned short bit, int pressed)
{
    if (pressed) modifiers |= bit;
    else modifiers &= (unsigned short)~bit;
}

int keyboard_decode_byte(unsigned char byte, key_event *event)
{
    static const unsigned char pause_tail[] = {0x1D,0x45,0xE1,0x9D,0xC5};

    if (pause_pos) {
        if (byte != pause_tail[pause_pos - 1]) {
            pause_pos = 0;
            return 0;
        }
        if (pause_pos++ != sizeof pause_tail) return 0;
        pause_pos = 0;
        *event = (key_event){KEY_PAUSE,0,0x45,1,1,modifiers};
        return 1; /* Pause has no normal break sequence. */
    }

    if (byte == 0xE1) {
        extended_prefix = 0;
        pause_pos = 1;
        return 0;
    }
    if (byte == 0xE0) {
        extended_prefix = 1;
        return 0;
    }

    unsigned char ext = extended_prefix;
    extended_prefix = 0;
    unsigned char sc = byte & 0x7F;
    unsigned char pressed = !(byte & 0x80);

    /* Print Screen fake Shift bytes are not actual modifier events. */
    if (ext && (sc == 0x2A || sc == 0x36)) return 0;

    unsigned index = sc + (ext ? 128u : 0u);
    unsigned char was_down = down[index];
    down[index] = pressed;

    key_code key = KEY_UNKNOWN;
    unsigned char ch = 0;

    if (ext) {
        switch (sc) {
        case 0x1C: key = KEY_ENTER; break;
        case 0x1D: key = KEY_RCTRL; modifier(MOD_RCTRL, pressed); break;
        case 0x35: key = KEY_CHAR; ch = '/'; break;
        case 0x37: key = KEY_PRINT_SCREEN; break;
        case 0x38: key = KEY_RALT; modifier(MOD_RALT, pressed); break;
        case 0x46: key = KEY_PAUSE; break;
        case 0x5B: key = KEY_LMETA; break;
        case 0x5C: key = KEY_RMETA; break;
        case 0x5D: key = KEY_MENU; break;
        default: key = navigation(sc); break;
        }
    } else {
        switch (sc) {
        case 0x01: key = KEY_ESCAPE; break;
        case 0x0E: key = KEY_BACKSPACE; break;
        case 0x0F: key = KEY_TAB; break;
        case 0x1C: key = KEY_ENTER; break;
        case 0x1D: key = KEY_LCTRL; modifier(MOD_LCTRL, pressed); break;
        case 0x2A: key = KEY_LSHIFT; modifier(MOD_LSHIFT, pressed); break;
        case 0x36: key = KEY_RSHIFT; modifier(MOD_RSHIFT, pressed); break;
        case 0x38: key = KEY_LALT; modifier(MOD_LALT, pressed); break;
        case 0x3A:
            key = KEY_CAPS_LOCK;
            if (pressed && !was_down) { modifiers ^= MOD_CAPS; led_dirty = 1; }
            break;
        case 0x45:
            key = KEY_NUM_LOCK;
            if (pressed && !was_down) { modifiers ^= MOD_NUM; led_dirty = 1; }
            break;
        case 0x46:
            key = KEY_SCROLL_LOCK;
            if (pressed && !was_down) { modifiers ^= MOD_SCROLL; led_dirty = 1; }
            break;
        case 0x37: key = KEY_CHAR; ch = '*'; break;
        case 0x4A: key = KEY_CHAR; ch = '-'; break;
        case 0x4E: key = KEY_CHAR; ch = '+'; break;
        case 0x57: key = KEY_F11; break;
        case 0x58: key = KEY_F12; break;
        default:
            if (sc >= 0x3B && sc <= 0x44) {
                key = (key_code)(KEY_F1 + sc - 0x3B);
            } else if (keypad_digit(sc)) {
                int numeric = !!(modifiers & MOD_NUM) ^ !!(modifiers & MOD_SHIFT);
                if (numeric) { key = KEY_CHAR; ch = keypad_digit(sc); }
                else key = navigation(sc);
            } else if (normal[sc]) {
                key = KEY_CHAR;
                ch = (unsigned char)normal[sc];
                int shift = !!(modifiers & MOD_SHIFT);
                if (ch >= 'a' && ch <= 'z') {
                    if (shift ^ !!(modifiers & MOD_CAPS)) ch -= 'a' - 'A';
                } else if (shift && shifted[sc]) {
                    ch = (unsigned char)shifted[sc];
                }
            }
            break;
        }
    }

    *event = (key_event){key, pressed ? ch : 0, sc, ext, pressed, modifiers};
    return key != KEY_UNKNOWN;
}

/* Controller setup is the only boot-time polling of the data port.
 * QEMU BIOS already configured the device and its scan-code set.
 */
static int controller_wait_input(void)
{
    for (unsigned int i = 0; i < CONTROLLER_BUDGET; ++i)
        if (!(io_in8(STATUS_PORT) & 0x02u)) return 1;
    return 0;
}

static int controller_command(unsigned char command)
{
    if (!controller_wait_input()) return 0;
    io_out8(STATUS_PORT, command);
    return 1;
}

static int controller_read(unsigned char *value)
{
    for (unsigned int i = 0; i < CONTROLLER_BUDGET; ++i) {
        unsigned char status = io_in8(STATUS_PORT);
        if (status & 1u) {
            unsigned char byte = io_in8(DATA_PORT);
            if (!(status & 0xE0u)) { *value = byte; return 1; }
        }
    }
    return 0;
}

int keyboard_enable_irq(void)
{
    unsigned char config;

    /* Disable both ports temporarily to isolate controller replies. */
    if (!controller_command(0xAD) || !controller_command(0xA7) ||
        !controller_wait_input()) return 0;

    unsigned int flushed = 0;
    while (io_in8(STATUS_PORT) & 1u) {
        (void)io_in8(DATA_PORT);
        if (++flushed >= 256u) return 0;
    }

    if (!controller_command(0x20) || !controller_read(&config)) return 0;
    /* Enable keyboard IRQ1; disable IRQ12 and auxiliary clock.
     * Keep firmware's existing scan-code translation setting.
     * Keep first port disabled until the explicit 0xAE command.
     */
    config = (unsigned char)((config | 0x31u) & 0x75u);
    if (!controller_command(0x60) || !controller_wait_input()) return 0;
    io_out8(DATA_PORT, config);

    if (!controller_command(0xAE) || !controller_wait_input()) return 0;
    return 1;
}

/* Producer runs in IRQ1, consumer runs with IF cleared on a single CPU. */
static void queue_push(key_event event)
{
    unsigned int head = queue_head;
    if (head - queue_tail >= QUEUE_SIZE) {
        ++dropped_count;
        return; /* Drop newest, preserving all already queued events. */
    }
    event_queue[head & QUEUE_MASK] = event;
    queue_head = head + 1u;
    (void)task_wait_wake_one_locked(&keyboard_waiters, 0);
}

static int queue_pop(key_event *event)
{
    unsigned int tail = queue_tail;
    if (tail == queue_head) return 0;
    *event = event_queue[tail & QUEUE_MASK];
    queue_tail = tail + 1u;
    return 1;
}

unsigned int keyboard_irq_count(void) { return irq_count; }
unsigned int keyboard_events_dropped(void) { return dropped_count; }

void keyboard_irq_handler(void)
{
    ++irq_count;
    unsigned char status = io_in8(STATUS_PORT);
    if (!(status & 1u)) return;

    unsigned char byte = io_in8(DATA_PORT);
    if (status & 0xE0u) return;
    if (led_response(byte)) {
        (void)task_wait_wake_one_locked(&keyboard_waiters, 0);
        return;
    }

    key_event event;
    if (keyboard_decode_byte(byte, &event)) queue_push(event);
}

int keyboard_wait_event(key_event *event, unsigned int deadline)
{
    arch_irq_state_t flags = task_irq_save();
    if (!event || !task_blocking_allowed_locked(flags)) {
        task_irq_restore(flags);
        return 0;
    }
    for (;;) {
        /* Check, enqueue and block atomically against IRQ1. The wait
           returns with IF still clear, even after a timeout or signal. */
        if (led_dirty || led_state != LED_IDLE)
            led_service(io_in8(STATUS_PORT));

        if (queue_pop(event)) {
            task_irq_restore(flags);
            return 1;
        }
        unsigned int now = timer_ticks();
        if (timer_deadline_reached(now, deadline)) {
            task_irq_restore(flags);
            return 0;
        }

        /* During active LED work, retry controller readiness within a
           tick; otherwise sleep until keyboard IRQ or refresh deadline. */
        unsigned int wait = deadline - now;
        if ((led_dirty || led_state != LED_IDLE) && wait > 1u) wait = 1u;
        task_wait_result result = task_wait_locked(&keyboard_waiters, wait, flags, 0);
        if (result != TASK_WAIT_OK && result != TASK_WAIT_TIMEOUT)
            interrupts_panic("Keyboard task wait failed");
    }
}
