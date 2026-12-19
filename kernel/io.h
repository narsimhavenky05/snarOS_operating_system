#ifndef SNAROS_IO_H
#define SNAROS_IO_H

#ifdef SNAROS_TEST
unsigned char io_in8(unsigned short port);
void io_out8(unsigned short port, unsigned char value);
#else
static inline unsigned char io_in8(unsigned short port)
{
    unsigned char value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void io_out8(unsigned short port, unsigned char value)
{
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}
#endif

#endif
