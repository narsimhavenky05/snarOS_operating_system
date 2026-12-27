#ifndef SNAROS_SERIAL_H
#define SNAROS_SERIAL_H
/* Polled diagnostic COM1; root boot/health writer or terminal panic.
   No allocation, no interrupts, no user input contents. */
void serial_initialize(void);
void serial_write(const char *text);
void serial_uint(unsigned int number);
#endif
