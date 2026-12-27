#include "serial.h"
#include "io.h"

#define COM1 0x3F8u
#define SERIAL_POLL_LIMIT 4096u
static int available;

void serial_initialize(void)
{
    available = 0;
    io_out8(COM1 + 1u, 0);    /* Disable UART interrupts. */
    io_out8(COM1 + 3u, 0x80); /* Access divisor latch. */
    io_out8(COM1, 1);         /* 115200 baud. */
    io_out8(COM1 + 1u, 0);
    io_out8(COM1 + 3u, 3);    /* 8N1. */
    io_out8(COM1 + 2u, 0xC7); /* Enable and clear FIFOs. */
    io_out8(COM1 + 4u, 3);    /* DTR + RTS, no UART IRQ. */
    /* 0xff commonly indicates an absent I/O device. */
    available = io_in8(COM1 + 5u) != 0xFFu;
}

static void serial_char(unsigned char value)
{
    if (!available) return;
    for (unsigned int poll = 0; poll < SERIAL_POLL_LIMIT; ++poll) {
        if (io_in8(COM1 + 5u) & 0x20u) {
            io_out8(COM1, value);
            return;
        }
    }
    /* Never wedge the kernel waiting on a missing or stuck UART. */
    available = 0;
}

void serial_write(const char *text)
{
    while (*text && available) {
        if (*text == '\n') serial_char('\r');
        serial_char((unsigned char)*text++);
    }
}

void serial_uint(unsigned int number)
{
    char buffer[11];
    unsigned int i = sizeof(buffer) - 1u;
    buffer[i] = 0;
    do {
        buffer[--i] = (char)('0' + number % 10u);
        number /= 10u;
    } while (number);
    serial_write(buffer + i);
}
