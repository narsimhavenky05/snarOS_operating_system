#define SNAROS_TEST
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../kernel/serial.c"

static unsigned char status = 0x20;
static unsigned int reads, writes, count;
static unsigned char dlab;
static char output[128];

unsigned char io_in8(unsigned short port)
{
    assert(port == COM1 + 5);
    ++reads;
    return status;
}
void io_out8(unsigned short port, unsigned char value)
{
    assert(port >= COM1 && port <= COM1 + 4);
    ++writes;
    if (port == COM1 + 3) dlab = value & 0x80;
    if (port == COM1 && !dlab) {
        assert(count < sizeof(output)-1);
        output[count++] = (char)value;
        output[count] = 0;
    }
}
int main(void)
{
    serial_initialize();
    assert(available && reads == 1 && writes == 7 && count == 0);
    serial_write("test\n"); serial_uint(0); serial_write(" "); serial_uint(0xFFFFFFFFu);
    assert(strcmp(output, "test\r\n0 4294967295") == 0);
    status = 0;
    unsigned int before = reads;
    serial_write("unavailable");
    assert(!available && reads - before == SERIAL_POLL_LIMIT);
    before = reads;
    serial_write("ignored");
    assert(reads == before);
    status = 0xFF;
    serial_initialize();
    assert(!available);
    puts("PASS: serial CRLF, decimal conversion, absent UART, bounded timeout");
}
