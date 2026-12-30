#include "console64.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum {W=160,H=80,STRIDE=176,COLS=12,ROWS=4};
static uint32_t fb[STRIDE*H];
static char serial[4096];
static unsigned n;
void serial64_char(char c){assert(n<sizeof(serial)-1);serial[n++]=c;serial[n]=0;}
void serial64_write(const char *s){while(*s)serial64_char(*s++);}
static uint32_t pixel(unsigned col,unsigned row,unsigned dx,unsigned dy)
{return fb[(8+row*16+dy)*STRIDE+8+col*12+dx];}
static uint64_t shape(unsigned col,unsigned row)
{
    uint32_t bg=fb[0];uint64_t bits=0;
    for(unsigned y=0;y<7;y++)for(unsigned x=0;x<5;x++)
        bits=bits*2+(pixel(col,row,x*2,y*2)!=bg);
    return bits;
}
static int cursor(unsigned col,unsigned row)
{return pixel(col,row,0,14)!=fb[0]&&pixel(col,row,9,15)!=fb[0];}
int main(void)
{
    struct boot64 b={.flags=BOOT64_FRAMEBUFFER,.fb_base=(uintptr_t)fb,.width=W,.height=H,
        .stride=STRIDE,.pixel_format=BOOT64_RGBX,.fb_size=sizeof fb};
    for(unsigned i=0;i<STRIDE*H;i++)fb[i]=0xdeadbeef;
    console64_init(&b);assert(cursor(0,0));
    console64_cursor(0);assert(!cursor(0,0));console64_cursor(1);assert(cursor(0,0));
    assert(fb[0]==0x0026160c);
    uint64_t shapes[95];
    for(unsigned i=32;i<=126;i++){
        console64_clear();console64_char((char)i);
        shapes[i-32]=shape(0,0);assert(!cursor(0,0)&&cursor(1,0));
        if(i!=32)assert(shapes[i-32]);else assert(!shapes[0]);
    }
    for(unsigned i=0;i<26;i++)assert(shapes['A'-32+i]!=shapes['a'-32+i]);
    for(unsigned i=0;i<95;i++)for(unsigned j=0;j<i;j++)assert(shapes[i]!=shapes[j]);
    console64_clear();console64_write("aB,!?");
    assert(shape(0,0)==shapes['a'-32]&&shape(1,0)==shapes['B'-32]);
    assert(shape(4,0)==shapes['?'-32]&&cursor(5,0));
    console64_char('\b');assert(!shape(4,0)&&cursor(4,0)&&!cursor(5,0));
    console64_clear();console64_write("123456789012");
    assert(cursor(0,1)&&!cursor(COLS-1,0));
    console64_char('\b');assert(cursor(COLS-1,0)&&!shape(COLS-1,0)&&!cursor(0,1));
    console64_clear();console64_write("a\nb\nc\nd\n");
    assert(shape(0,0)==shapes['b'-32]&&shape(0,1)==shapes['c'-32]&&shape(0,2)==shapes['d'-32]);
    assert(cursor(0,3)&&!shape(0,3)&&!cursor(1,2));
    console64_clear();assert(cursor(0,0)&&!shape(0,0)&&!cursor(0,3));
    for(unsigned y=0;y<H;y++)for(unsigned x=W;x<STRIDE;x++)assert(fb[y*STRIDE+x]==0xdeadbeef);
    b.pixel_format=BOOT64_BGRX;console64_init(&b);assert(fb[0]==0x000c1626);
    assert(pixel(0,0,0,14)==0x00c5f2de);
    b.flags=0;console64_init(&b);unsigned before=n;console64_write("Serial Only\n");
    assert(!strcmp(serial+before,"Serial Only\r\n"));
    puts("PASS: all 95 distinct printable ASCII glyphs, lowercase, RGB/BGR, stride, cursor, clear, backspace, wrapping, scrolling and serial fallback");
}
