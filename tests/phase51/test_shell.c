#include "shell51.h"
#include "console64.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static char serial[512];
static unsigned n;
void serial64_char(char c){assert(n+1<sizeof serial);serial[n++]=c;serial[n]=0;}
void serial64_write(const char *s){while(*s)serial64_char(*s++);}
static uint32_t fb[800*400];
int main(void)
{
    struct history51 h={0};
    assert(!history51_nav(&h,"",1));
    char line[160];
    for(unsigned i=0;i<18;i++){snprintf(line,sizeof line,"echo %u",i);history51_add(&h,line);}
    assert(h.count==16&&!strcmp(h.lines[0],"echo 2"));
    assert(!strcmp(history51_nav(&h,"draft",1),"echo 17"));
    assert(!strcmp(history51_nav(&h,"",0),"draft"));
    memset(line,'x',159);line[159]=0;history51_add(&h,line);
    assert(strlen(h.lines[15])==127);
    struct boot64 b={.flags=BOOT64_FRAMEBUFFER,.fb_base=(uintptr_t)fb,.width=800,.height=400,
        .stride=800,.pixel_format=BOOT64_RGBX,.fb_size=sizeof fb};
    for(unsigned i=0;i<3;i++)console64_write("Hello from Ring 3 snarOS!\n");
    assert(strstr(serial,"Hello")&&fb[0]==0);
    console64_init(&b);n=0;
    console64_write(SHELL51_WELCOME);console64_write("snarOS> ");
    assert(!strcmp(serial,"Welcome to snarOS\r\n\r\nType 'help' for available commands.\r\n\r\nsnarOS> "));
    unsigned pixel=(8+4*16+14)*800+8+8*12;
    assert(fb[pixel]!=fb[0]);console64_cursor(0);assert(fb[pixel]==fb[0]);
    console64_cursor(1);assert(fb[pixel]!=fb[0]);
    console64_move(-8);
    assert(fb[pixel]==fb[0]&&fb[pixel-96]!=fb[0]);
    console64_move(8);
    assert(fb[pixel]!=fb[0]);
    for(unsigned i=0;i<60;i++)console64_char('a');
    console64_move(-60);
    assert(fb[pixel]!=fb[0]);
    puts("PASS: Phase 51 history, welcome, cursor and early serial output");
}
