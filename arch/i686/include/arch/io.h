#ifndef SNAROS_ARCH_IO_H
#define SNAROS_ARCH_IO_H

#ifdef SNAROS_TEST
unsigned char io_in8(unsigned short port);
void io_out8(unsigned short port, unsigned char value);
static inline unsigned char arch_io_in8(unsigned short port) { return io_in8(port); }
static inline void arch_io_out8(unsigned short port, unsigned char value) { io_out8(port, value); }
#else
static inline unsigned char arch_io_in8(unsigned short port)
{
    unsigned char value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void arch_io_out8(unsigned short port, unsigned char value)
{
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}
#endif

#endif
