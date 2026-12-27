#ifndef SNAROS_IO_H
#define SNAROS_IO_H
#include <arch/io.h>
/* Legacy driver API: native I/O instructions live only in the target. */
#ifndef SNAROS_TEST
static inline unsigned char io_in8(unsigned short port) { return arch_io_in8(port); }
static inline void io_out8(unsigned short port, unsigned char value) { arch_io_out8(port, value); }
#endif
#endif
