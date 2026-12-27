#ifndef SNAROS_ARCH_CONSOLE_H
#define SNAROS_ARCH_CONSOLE_H
#include <arch/memory.h>
#include <arch/io.h>
static inline volatile uint16_t *arch_console_cells(void)
{
    return (volatile uint16_t *)(arch_ptr_t)ARCH_VGA_ADDRESS;
}
static inline void arch_console_cursor(uint16_t pos)
{
    arch_io_out8(0x3D4, 0x0F);
    arch_io_out8(0x3D5, (unsigned char)pos);
    arch_io_out8(0x3D4, 0x0E);
    arch_io_out8(0x3D5, (unsigned char)(pos >> 8));
}
static inline void arch_console_enable_cursor(void)
{
    arch_io_out8(0x3D4, 0x0A);
    arch_io_out8(0x3D5, (arch_io_in8(0x3D5) & 0xC0) | 0x0D);
    arch_io_out8(0x3D4, 0x0B);
    arch_io_out8(0x3D5, (arch_io_in8(0x3D5) & 0xE0) | 0x0F);
}
#endif
