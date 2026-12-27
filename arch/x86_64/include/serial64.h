#ifndef SNAROS_SERIAL64_H
#define SNAROS_SERIAL64_H
#include <stdint.h>
static inline void io64_out(uint16_t port,uint8_t value)
{
    __asm__ volatile("outb %0,%1"::"a"(value),"Nd"(port));
}
static inline uint8_t io64_in(uint16_t port)
{
    uint8_t value;
    __asm__ volatile("inb %1,%0":"=a"(value):"Nd"(port));
    return value;
}
static inline void serial64_init(void)
{
    io64_out(0x3f9,0); io64_out(0x3fb,0x80); io64_out(0x3f8,1);
    io64_out(0x3f9,0); io64_out(0x3fb,3); io64_out(0x3fa,0xc7);
    io64_out(0x3fc,0x0b);
}
static inline void serial64_char(char c)
{
    for(unsigned i=0;i<100000;i++){
        uint8_t status=io64_in(0x3fd);
        if(status==0xff)return;
        if(status&0x20){io64_out(0x3f8,(uint8_t)c);return;}
    }
}
static inline void serial64_write(const char *s)
{
    while(*s){if(*s=='\n')serial64_char('\r');serial64_char(*s++);}
}
static inline void serial64_hex(uint64_t v)
{
    for(int i=60;i>=0;i-=4)serial64_char("0123456789abcdef"[(v>>i)&15]);
}
static inline __attribute__((noreturn)) void halt64(void)
{
    for(;;)__asm__ volatile("cli; hlt":::"memory");
}
#endif
