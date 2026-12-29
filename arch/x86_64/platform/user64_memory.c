#include "user64.h"
#include "pmm64.h"
#include "vmm64.h"
#include "platform64.h"
#include "serial64.h"
#define PRESENT UINT64_C(1)
#define USER UINT64_C(4)
#define MASK UINT64_C(0x000ffffffffff000)
static uint64_t *table(uint64_t p){return (void *)(uintptr_t)p;}
static int alloc(uint64_t *p)
{
    if(!pmm64_alloc(pmm64_boot_state(),1,1,0,p))return 0;
    for(unsigned i=0;i<512;i++)table(*p)[i]=0;
    return 1;
}
static void release(uint64_t p)
{
    if(p&&!pmm64_free(pmm64_boot_state(),p,1))halt64();
}
void user64_space_destroy(struct user64_space *s)
{
    if(!vmm64_on_kernel_root())halt64();
    if(s->pt)for(unsigned i=0;i<512;i++){
        uint64_t e=table(s->pt)[i];if(e&PRESENT)release(e&MASK);
    }
    release(s->pt);release(s->pd);release(s->pdpt);release(s->root);
    *s=(struct user64_space){0};
}
static int map(struct user64_space *s,uint64_t va,uint64_t perms)
{
    if(va<USER64_BASE||va>=USER64_TOP||(va&4095)||s->pages>=USER64_MAX_PAGES)return 0;
    unsigned i=(unsigned)((va-USER64_BASE)/4096);
    uint64_t p;if(table(s->pt)[i]||!alloc(&p))return 0;
    table(s->pt)[i]=p|PRESENT|USER|perms;s->pages++;return 1;
}
uint64_t user64_physical(const struct user64_space *s,uint64_t va)
{
    if(!s||!s->pt||va<USER64_BASE||va>=USER64_TOP)return 0;
    uint64_t e=table(s->pt)[(va-USER64_BASE)/4096];
    if((e&(PRESENT|USER))!=(PRESENT|USER))return 0;
    return (e&MASK)+(va&4095);
}
int user64_copy_from(const struct user64_space *s,void *dest,uint64_t src,size_t n)
{
    if(n>256||src<USER64_BASE||src>=USER64_TOP||n>USER64_TOP-src)return 0;
    for(size_t i=0;i<n;i++)if(!user64_physical(s,src+i))return 0;
    unsigned char *d=dest;for(size_t i=0;i<n;i++)d[i]=*(const unsigned char *)(uintptr_t)user64_physical(s,src+i);
    return 1;
}
int user64_space_load(struct user64_space *s,const void *data,size_t size,uint64_t *entry)
{
    struct user64_plan plan;
    if(!s||s->root||!entry||!vmm64_on_kernel_root()||!user64_elf_plan(data,size,&plan))return 0;
    if(!alloc(&s->root)||!alloc(&s->pdpt)||!alloc(&s->pd)||!alloc(&s->pt))goto fail;
    if(!vmm64_user_root_sync(s->root))goto fail;
    table(s->root)[1]=s->pdpt|7;
    table(s->pdpt)[0]=s->pd|7;table(s->pd)[0]=s->pt|7;
    for(unsigned i=0;i<plan.count;i++){
        const struct user64_segment *seg=&plan.seg[i];
        uint64_t flags=(seg->flags&2?VMM64_RW:0)|(seg->flags&1?0:VMM64_NX);
        for(uint64_t pos=0;pos<seg->mem;pos+=4096)
            if(!map(s,seg->va+pos,flags))goto fail;
        for(uint64_t j=0;j<seg->files;j++)
            *(unsigned char *)(uintptr_t)user64_physical(s,seg->va+j)=((const unsigned char *)data)[seg->offset+j];
    }
    for(uint64_t va=USER64_STACK;va<USER64_TOP;va+=4096)
        if(!map(s,va,VMM64_RW|VMM64_NX))goto fail;
    *entry=plan.entry;return 1;
fail:
    user64_space_destroy(s);return 0;
}
int user64_copy_to(const struct user64_space *s,uint64_t dst,const void *src,size_t n)
{
    if(!s||!s->pt||(!src&&n)||n>256||dst<USER64_BASE||dst>=USER64_TOP||n>USER64_TOP-dst)return 0;
    for(size_t i=0;i<n;i++){
        uint64_t e=table(s->pt)[(dst+i-USER64_BASE)/4096];
        if((e&7)!=7||!(e&MASK))return 0;
    }
    for(size_t i=0;i<n;i++)*(uint8_t *)(uintptr_t)user64_physical(s,dst+i)=((const uint8_t *)src)[i];
    return 1;
}
