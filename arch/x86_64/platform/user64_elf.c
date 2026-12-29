#include "user64.h"
static uint64_t get(const unsigned char *p,unsigned n)
{
    uint64_t x=0;for(unsigned i=0;i<n;i++)x|=(uint64_t)p[i]<<(8*i);return x;
}
int user64_elf_plan(const void *data,size_t size,struct user64_plan *out)
{
    if(!data||!out||size<64)return 0;
    const unsigned char *p=data;
    if(get(p,4)!=0x464c457f||p[4]!=2||p[5]!=1||p[6]!=1||
        get(p+16,2)!=2||get(p+18,2)!=62||get(p+20,4)!=1||
        get(p+52,2)!=64||get(p+54,2)!=56)return 0;
    uint64_t off=get(p+32,8),entry=get(p+24,8);
    unsigned n=(unsigned)get(p+56,2),pages=4,has_entry=0;
    struct user64_plan plan={.entry=entry};
    if(!n||n>USER64_MAX_SEGMENTS||off>size||n*56>size-off)return 0;
    for(unsigned i=0;i<n;i++){
        const unsigned char *h=p+off+i*56;
        uint64_t type=get(h,4);
        if(type==0||type==0x6474e551)continue; /* NULL or GNU_STACK */
        if(type!=1)return 0; /* no dynamic loader, interpreter, TLS */
        struct user64_segment s={.flags=(unsigned)get(h+4,4),.offset=get(h+8,8),
            .va=get(h+16,8),.files=get(h+32,8),.mem=get(h+40,8)};
        if((s.flags!=4&&s.flags!=5&&s.flags!=6)||!s.mem||s.files>s.mem||
           s.offset>size||s.files>size-s.offset||s.va<USER64_BASE+4096||
           s.va>=USER64_GUARD||s.mem>USER64_GUARD-s.va||
           (s.va&4095)||(s.offset&4095)||get(h+48,8)!=4096)return 0;
        uint64_t end=(s.va+s.mem+4095)&~UINT64_C(4095);
        for(unsigned j=0;j<plan.count;j++){
            struct user64_segment *t=&plan.seg[j];
            uint64_t te=(t->va+t->mem+4095)&~UINT64_C(4095);
            if(s.va<te&&t->va<end)return 0;
        }
        pages+=(unsigned)((end-s.va)/4096);
        if(pages>USER64_MAX_PAGES)return 0;
        if((s.flags&1)&&entry>=s.va&&entry-s.va<s.files)has_entry=1;
        plan.seg[plan.count++]=s;
    }
    if(!has_entry)return 0;
    *out=plan;return 1;
}
