#include "console64.h"
#include "platform64.h"
#include "serial64.h"
static struct key64 state;
static volatile unsigned head,tail;
static char queue[128];
static int wait_input(void){for(unsigned i=0;i<100000;i++)if(!(io64_in(0x64)&2))return 1;return 0;}
static int command(uint8_t b){if(!wait_input())return 0;io64_out(0x64,b);return 1;}
static int data(uint8_t b){if(!wait_input())return 0;io64_out(0x60,b);return 1;}
static int get_response(void){for(unsigned i=0;i<100000;i++){uint8_t s=io64_in(0x64);if(s&1){uint8_t b=io64_in(0x60);if(!(s&0xe0))return b;}}return -1;}
static int keyboard_command(uint8_t b){for(unsigned i=0;i<3;i++){if(!data(b))return 0;int r=get_response();if(r==0xfa)return 1;if(r!=0xfe)return 0;}return 0;}
int keyboard64_init(void)
{
    if(!command(0xad)||!command(0xa7))return 0;
    for(unsigned i=0;i<64&&(io64_in(0x64)&1);i++)(void)io64_in(0x60);
    if(!command(0x20))return 0;
    int cfg=get_response();if(cfg<0)return 0;
    /* Disable IRQs during command exchange, translation to set 1. */
    cfg=(cfg|0x40)&~3;
    if(!command(0x60)||!data((uint8_t)cfg)||!command(0xae))return 0;
    if(!keyboard_command(0xf5)||!keyboard_command(0xf0)||!keyboard_command(2)||!keyboard_command(0xf4))return 0;
    if(!command(0x20))return 0;
    cfg=get_response();if(cfg<0)return 0;
    if(!command(0x60)||!data((uint8_t)((cfg|0x41)&~0x12))||!platform64_route_keyboard())return 0;
    serial64_write("SNAROS P29 PS2 IRQ QUEUE READY\n");return 1;
}
void keyboard64_irq(void)
{
    for(unsigned i=0;i<32;i++){
        uint8_t s=io64_in(0x64);if(!(s&1))break;
        unsigned b=io64_in(0x60);if(s&0xe0)continue;
        char c=key64_decode(&state,b);unsigned next=(head+1)%128;
        if(c&&next!=tail){queue[head]=c;__asm__ volatile("":::"memory");head=next;}
    }
}
int keyboard64_get(void)
{
    uint64_t f=irq64_save();int c=-1;
    if(head!=tail){c=(unsigned char)queue[tail];tail=(tail+1)%128;}
    irq64_restore(f);return c;
}
