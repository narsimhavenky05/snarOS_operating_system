#include "user64.h"
#include "pmm64.h"
#include "vmm64.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* Host model of PMM, using real aligned memory for identity aliases. */
static _Alignas(4096) uint64_t pool[160][512];
static unsigned busy[160],live,attempts,limit=160;
static struct pmm64 fake;
struct pmm64 *pmm64_boot_state(void){return &fake;}
int pmm64_alloc(struct pmm64 *p,uint64_t count,uint64_t align,uint64_t cap,uint64_t *out)
{
    assert(p==&fake&&count==1&&align==1&&!cap);
    if(attempts++>=limit)return 0;
    for(unsigned i=0;i<160;i++)if(!busy[i]){
        busy[i]=1;live++;memset(pool[i],0xa5,4096);*out=(uintptr_t)pool[i];return 1;
    }
    return 0;
}
int pmm64_free(struct pmm64 *p,uint64_t pa,uint64_t n)
{
    assert(p==&fake&&n==1&&pa>=(uintptr_t)pool&&pa<(uintptr_t)pool+sizeof pool&&!(pa&4095));
    unsigned i=(unsigned)((pa-(uintptr_t)pool)/4096);assert(busy[i]);busy[i]=0;live--;return 1;
}
int vmm64_on_kernel_root(void){return 1;}
int vmm64_user_root_sync(uint64_t root)
{
    uint64_t *p=(void *)(uintptr_t)root;p[0]=0x123003;p[511]=0x456003;return 1;
}
static uint64_t le(const unsigned char *p,unsigned n)
{uint64_t x=0;for(unsigned i=0;i<n;i++)x|=(uint64_t)p[i]<<(8*i);return x;}
static void put(unsigned char *p,unsigned n,uint64_t x)
{for(unsigned i=0;i<n;i++)p[i]=(unsigned char)(x>>(8*i));}
static void reject(unsigned char *buf,const unsigned char *orig,size_t n,size_t pos,unsigned bytes,uint64_t value)
{
    memcpy(buf,orig,n);put(buf+pos,bytes,value);
    struct user64_plan plan;
    assert(!user64_elf_plan(buf,n,&plan));
}
int main(int argc,char **argv)
{
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);
    assert(!fseek(f,0,SEEK_END));long bytes=ftell(f);assert(bytes>64);rewind(f);
    size_t n=(size_t)bytes;unsigned char *elf=malloc(n),*tmp=malloc(n);assert(elf&&tmp);
    assert(fread(elf,1,n,f)==n);fclose(f);
    struct user64_plan plan;assert(user64_elf_plan(elf,n,&plan)&&plan.count==3);
    for(size_t i=0;i<64;i++)assert(!user64_elf_plan(elf,i,&plan));
    size_t ph=(size_t)le(elf+32,8);
    reject(tmp,elf,n,0,4,0);reject(tmp,elf,n,4,1,1);reject(tmp,elf,n,5,1,2);
    reject(tmp,elf,n,18,2,3);reject(tmp,elf,n,16,2,3);reject(tmp,elf,n,24,8,0);
    reject(tmp,elf,n,32,8,UINT64_MAX);reject(tmp,elf,n,56,2,65535);
    reject(tmp,elf,n,ph,4,3);reject(tmp,elf,n,ph+4,4,7);
    reject(tmp,elf,n,ph+8,8,UINT64_MAX);reject(tmp,elf,n,ph+16,8,USER64_GUARD);
    reject(tmp,elf,n,ph+32,8,UINT64_MAX);reject(tmp,elf,n,ph+40,8,UINT64_MAX);
    reject(tmp,elf,n,ph+56+16,8,le(elf+ph+16,8));
    assert(user64_elf_plan(elf,n,&plan));
    struct user64_space a={0},b={0};uint64_t ep;
    assert(user64_space_load(&a,elf,n,&ep)&&ep==plan.entry);
    unsigned needed=live;
    assert(user64_space_load(&b,elf,n,&ep)&&live==needed*2&&a.root!=b.root);
    uint64_t *root=(void *)(uintptr_t)a.root,*pt=(void *)(uintptr_t)a.pt;
    assert(root[0]==0x123003&&root[511]==0x456003&&root[1]==(a.pdpt|7));
    assert(*(uint64_t *)(uintptr_t)a.pdpt==(a.pd|7)&&*(uint64_t *)(uintptr_t)a.pd==(a.pt|7));
    for(unsigned i=0;i<plan.count;i++){
        struct user64_segment *s=&plan.seg[i];
        uint64_t pa=user64_physical(&a,s->va),pb=user64_physical(&b,s->va);
        assert(pa&&pb&&pa!=pb);
        uint64_t flags=pt[(s->va-USER64_BASE)/4096];
        assert((flags&7)==(s->flags&2?7:5));
        assert(!!(flags&VMM64_NX)==!(s->flags&1));
        for(uint64_t j=0;j<s->mem;j++){
            uint8_t *x=(void *)(uintptr_t)user64_physical(&a,s->va+j);
            assert(*x==(j<s->files?elf[s->offset+j]:0));
        }
        unsigned char out[8];
        assert(user64_copy_from(&a,out,s->va,8));
        assert(!memcmp(out,elf+s->offset,8));
    }
    unsigned char out[256];memset(out,0x99,sizeof out);
    assert(!user64_copy_from(&a,out,0,1)&&!user64_copy_from(&a,out,UINT64_MAX,1));
    assert(!user64_copy_from(&a,out,USER64_TOP-1,2)&&!user64_copy_from(&a,out,USER64_GUARD,1));
    assert(!user64_copy_from(&a,out,USER64_STACK,257));
    assert(!user64_physical(&a,USER64_GUARD)&&!user64_physical(&a,USER64_BASE));
    assert(user64_copy_from(&a,out,USER64_STACK+4095,2)&&out[0]==0&&out[1]==0);
    assert(!user64_copy_from(&a,out,USER64_TOP-1,2));
    for(uint64_t va=USER64_STACK;va<USER64_TOP;va+=4096)
        assert((pt[(va-USER64_BASE)/4096]&(7|VMM64_NX))==(7|VMM64_NX));
    memset(out,0x5a,sizeof out);
    assert(!user64_copy_to(&a,plan.entry,out,1)&&!user64_copy_to(&a,USER64_GUARD,out,1));
    assert(!user64_copy_to(&a,USER64_TOP-1,out,2));
    assert(*(uint8_t *)(uintptr_t)user64_physical(&a,USER64_TOP-1)==0);
    assert(user64_copy_to(&a,USER64_STACK+4095,out,2));
    assert(user64_copy_from(&a,out,USER64_STACK+4095,2)&&out[0]==0x5a&&out[1]==0x5a);
    user64_space_destroy(&a);user64_space_destroy(&b);assert(!live&&!a.root&&!b.root);
    for(unsigned i=0;i<needed;i++){
        attempts=0;limit=i;ep=123;
        assert(!user64_space_load(&a,elf,n,&ep)&&!live&&!a.root&&!a.pt&&ep==123);
    }
    free(tmp);free(elf);
    puts("PHASE 31-35 HOST USER TEST PASS (actual ELF, W^X, private frames, BSS, guard, copy bounds, allocation rollback)");
}
