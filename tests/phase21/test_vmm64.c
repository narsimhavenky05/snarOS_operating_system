#include "vmm64.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static _Alignas(4096) uint64_t pool[VMM64_POOL_PAGES][512];
static struct vmm64 v;
static const uint64_t phys=UINT64_C(0x100000000),rw=VMM64_RW|VMM64_NX;
static const uint64_t va=VMM64_TEST_VA;
static void translation(uint64_t address,uint64_t physical,uint64_t flags,uint64_t size)
{
    uint64_t p=0,f=0,s=0;
    assert(vmm64_translate(&v,address,&p,&f,&s)&&p==physical&&f==flags&&s==size);
}
static void absent(uint64_t address)
{
    uint64_t p=99,f=99,s=99;
    assert(!vmm64_translate(&v,address,&p,&f,&s)&&p==99&&f==99&&s==99);
}
static void unmap(uint64_t address,uint64_t physical)
{
    uint64_t p=0;assert(vmm64_unmap(&v,address,&p)&&p==physical);absent(address);
}
int main(void)
{
    assert(!vmm64_init(&v,&pool[0][0],phys,512,32));
    assert(!vmm64_init(&v,&pool[0][0],phys+1,512,48));
    assert(!vmm64_init(&v,&pool[0][0],phys,513,48));
    assert(vmm64_init(&v,&pool[0][0],phys,512,48));
    assert(v.used==1);
    assert(vmm64_map(&v,va,phys+VMM64_LARGE,VMM64_LARGE,rw));
    translation(va+VMM64_LARGE-1,phys+2*VMM64_LARGE-1,rw,VMM64_LARGE);
    assert(!vmm64_map(&v,va+VMM64_PAGE,0,VMM64_PAGE,rw));
    uint64_t out=99;assert(!vmm64_unmap(&v,va,&out)&&out==99);
    assert(vmm64_map(&v,va+VMM64_LARGE,phys,VMM64_PAGE,VMM64_NX));
    translation(va+VMM64_LARGE+4095,phys+4095,VMM64_NX,VMM64_PAGE);
    assert(!vmm64_map(&v,va+VMM64_LARGE,0,VMM64_PAGE,0));
    unmap(va+VMM64_LARGE,phys);
    assert(v.used==3);
    assert(!vmm64_map(&v,0,phys,VMM64_PAGE,rw));
    assert(!vmm64_map(&v,0x800000000000,phys,VMM64_PAGE,rw));
    assert(!vmm64_map(&v,UINT64_C(0xffff7ffffffff000),phys,VMM64_PAGE,rw));
    assert(!vmm64_map(&v,va+1,phys,VMM64_PAGE,rw));
    assert(!vmm64_map(&v,va+VMM64_LARGE,phys+1,VMM64_PAGE,rw));
    assert(!vmm64_map(&v,va+VMM64_LARGE,UINT64_C(1)<<48,VMM64_PAGE,rw));
    assert(!vmm64_map(&v,va+VMM64_LARGE,phys,VMM64_PAGE,VMM64_RW));
    assert(!vmm64_map(&v,va+VMM64_LARGE,phys,VMM64_PAGE,4));
    assert(!vmm64_map(&v,va+VMM64_LARGE,phys,512,rw));
    assert(v.used==3);
    assert(vmm64_map(&v,UINT64_C(0xfffffffffffff000),phys,VMM64_PAGE,0));
    translation(UINT64_MAX,phys+4095,0,VMM64_PAGE);
    unmap(UINT64_C(0xfffffffffffff000),phys);
    assert(v.used==3);

    /* OOM while linking new intermediate levels must not leak pages or slots. */
    for(unsigned n=1;n<4;n++){
        assert(vmm64_init(&v,&pool[0][0],phys,n,48));
        assert(!vmm64_map(&v,va,phys,VMM64_PAGE,rw));
        absent(va);assert(v.used==1);
        for(unsigned i=0;i<512;i++)assert(pool[0][i]==0);
    }
    assert(vmm64_init(&v,&pool[0][0],phys,4,48));
    assert(vmm64_map(&v,va,phys,VMM64_PAGE,rw));
    assert(!vmm64_map(&v,va+VMM64_LARGE,phys,VMM64_PAGE,rw));
    translation(va,phys,rw,VMM64_PAGE);assert(v.used==4);
    unmap(va,phys);assert(v.used==1);
    assert(vmm64_map(&v,va+VMM64_LARGE,phys,VMM64_PAGE,rw));
    unmap(va+VMM64_LARGE,phys);assert(v.used==1);

    /* Reference model: random map/unmap across 128 distinct PML4 indices. */
    assert(vmm64_init(&v,&pool[0][0],phys,512,48));
    unsigned present[128]={0};uint32_t seed=1;
    for(unsigned n=0;n<12000;n++){
        seed=1664525u*seed+1013904223u;
        unsigned i=(seed>>16)&127;
        uint64_t address=va+(uint64_t)i*UINT64_C(0x8000000000);
        uint64_t pa=phys+(uint64_t)i*VMM64_PAGE;
        if(present[i]){unmap(address,pa);present[i]=0;}
        else {assert(vmm64_map(&v,address,pa,VMM64_PAGE,rw));present[i]=1;}
        for(unsigned j=0;j<128;j++){
            uint64_t at=va+(uint64_t)j*UINT64_C(0x8000000000);
            if(present[j])translation(at+13,phys+(uint64_t)j*VMM64_PAGE+13,rw,VMM64_PAGE);
            else absent(at);
        }
    }
    for(unsigned i=0;i<128;i++)if(present[i])unmap(va+(uint64_t)i*UINT64_C(0x8000000000),phys+(uint64_t)i*VMM64_PAGE);
    assert(v.used==1);
    puts("PASS: VMM canonical/physical bounds, 4K/2M leaves, W^X, collisions, OOM rollback, 12000 randomized operations and reclamation");
}
