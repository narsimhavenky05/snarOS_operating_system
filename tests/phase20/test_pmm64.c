#include "pmm64.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define P PMM64_PAGE_SIZE
#define HIGH (UINT64_C(1)<<32)
#define LIMIT (UINT64_C(1)<<34)
#define SMALL_FRAMES 769u
#define SMALL_WORDS ((SMALL_FRAMES+63)/64)
struct extended_descriptor {struct boot64_descriptor d;uint64_t ignored;};
_Static_assert(sizeof(struct extended_descriptor)==48,"test stride");
static struct extended_descriptor desc(uint32_t type,uint64_t base,uint64_t frames,uint64_t attr)
{
    struct extended_descriptor x={{type,0,base,0,frames,attr},UINT64_MAX};
    return x;
}
static void stats(const struct pmm64 *p,uint64_t managed,uint64_t allocated)
{
    struct pmm64_stats s;
    assert(pmm64_stats(p,&s)&&s.managed_frames==managed&&s.allocated_frames==allocated&&
           s.free_frames==managed-allocated&&pmm64_check(p));
}
static void test_map(void)
{
    struct pmm64 p={0};
    uint64_t eligible[SMALL_WORDS],used[SMALL_WORDS];
    const uint64_t low=PMM64_LOW_RESERVED,cap=SMALL_FRAMES*P;
    /* deliberately unsorted, duplicated conventional coverage, reserved override,
       runtime-conventional overlap, unaligned explicit reservations, clipping. */
    struct extended_descriptor map[]={
        desc(0,low+3*P,2,0),
        desc(7,low,32,0),
        desc(7,0,SMALL_FRAMES,0),
        desc(7,low+10*P,2,PMM64_EFI_RUNTIME),
        desc(11,low+20*P,3,0),
        desc(7,cap-P,2,0),
        desc(7,cap+16*P,20,0)
    };
    struct pmm64_region rs[]={{low+8*P+1,P},{low+16*P,1},{cap-P+7,20},{0,0}};
    assert(pmm64_init(&p,eligible,used,SMALL_WORDS,cap,map,sizeof map,sizeof map[0],rs,4));
    uint64_t expected=0;
    for(unsigned f=0;f<SMALL_FRAMES;f++){
        uint64_t addr=f*P;
        int ok=f>=256 && f!=259 && f!=260 && f!=264 && f!=265 &&
               f!=266 && f!=267 && f!=272 && f!=276 && f!=277 && f!=278 && f!=SMALL_FRAMES-1;
        assert(pmm64_is_managed(&p,addr)==ok);
        expected+=(unsigned)ok;
    }
    assert(expected==502);
    stats(&p,expected,0);
    assert(!pmm64_is_managed(&p,low+1)&&!pmm64_is_managed(&p,cap));
    uint64_t out=UINT64_MAX;
    assert(!pmm64_alloc(&p,4,1,low+4*P,&out)&&out==UINT64_MAX);
    assert(pmm64_alloc(&p,3,1,low+3*P,&out)&&out==low);
    stats(&p,expected,3);
    assert(!pmm64_free(&p,low,4)); /* atomic rejection: fourth page is reserved */
    for(unsigned i=0;i<3;i++)assert(pmm64_is_allocated(&p,low+i*P));
    assert(pmm64_free(&p,low,3)&&!pmm64_free(&p,low,3));
    assert(pmm64_alloc(&p,4,8,0,&out)&&out==low+24*P);
    assert(pmm64_free(&p,out,4));
    stats(&p,expected,0);
    /* Full exhaustion then deterministic reuse, preserving output on failure. */
    uint64_t all[SMALL_FRAMES],count=0;
    while(pmm64_alloc(&p,1,1,0,&out)){
        assert(count<SMALL_FRAMES);
        assert(!count||out>all[count-1]);all[count++]=out;
    }
    assert(count==expected&&out==all[count-1]);
    stats(&p,expected,expected);
    for(uint64_t i=count;i>0;i--)assert(pmm64_free(&p,all[i-1],1));
    stats(&p,expected,0);
    puts("PASS: variable descriptor stride, reserved precedence, deduplication, clipping, alignment, exhaustion and exact reuse");
}
static void test_high(void)
{
    struct pmm64 p={0};
    size_t words=(size_t)(LIMIT/P/64);
    uint64_t *e=calloc(words,sizeof(*e)),*u=calloc(words,sizeof(*u));
    assert(e&&u);
    struct extended_descriptor map[]={desc(7,HIGH+8*P,72,0),
        desc(0,HIGH+16*P,2,0),desc(7,LIMIT-2*P,4,0)};
    struct pmm64_region rs[]={{HIGH+24*P+2,2*P}};
    assert(pmm64_init(&p,e,u,words,LIMIT,map,sizeof map,sizeof map[0],rs,1));
    stats(&p,69,0);
    uint64_t out=UINT64_MAX;
    assert(!pmm64_alloc(&p,1,1,HIGH,&out)&&out==UINT64_MAX);
    assert(pmm64_alloc(&p,4,8,0,&out)&&out==HIGH+8*P);
    for(unsigned i=0;i<4;i++)assert(pmm64_is_allocated(&p,out+i*P));
    assert(out>UINT32_MAX&&pmm64_free(&p,out,4));
    assert(!pmm64_is_managed(&p,LIMIT)&&pmm64_is_managed(&p,LIMIT-P));
    stats(&p,69,0);
    free(e);free(u);
    puts("PASS: physical addresses above 4 GiB, upper-bound clipping and sub-4-GiB ceiling rejection");
}
static void test_invalid(void)
{
    struct pmm64 p={0};uint64_t e[SMALL_WORDS],u[SMALL_WORDS];
    uint64_t cap=SMALL_FRAMES*P,out=UINT64_MAX;
    struct extended_descriptor good=desc(7,PMM64_LOW_RESERVED,8,0),bad=good;
    struct pmm64_region r={UINT64_MAX-2,4};
    assert(!pmm64_init(&p,e,u,SMALL_WORDS,cap,&good,sizeof good-1,sizeof good,0,0));
    assert(!pmm64_init(&p,e,u,SMALL_WORDS,cap,&good,sizeof good,39,0,0));
    assert(!pmm64_init(&p,e,e,SMALL_WORDS,cap,&good,sizeof good,sizeof good,0,0));
    assert(!pmm64_init(&p,e,u,1,cap,&good,sizeof good,sizeof good,0,0));
    assert(!pmm64_init(&p,e,u,SMALL_WORDS,cap,&good,sizeof good,sizeof good,&r,1));
    bad.d.physical_start++;
    assert(!pmm64_init(&p,e,u,SMALL_WORDS,cap,&bad,sizeof bad,sizeof bad,0,0));
    bad=good;bad.d.pages=0;
    assert(!pmm64_init(&p,e,u,SMALL_WORDS,cap,&bad,sizeof bad,sizeof bad,0,0));
    bad.d.pages=UINT64_MAX;
    assert(!pmm64_init(&p,e,u,SMALL_WORDS,cap,&bad,sizeof bad,sizeof bad,0,0));
    assert(!pmm64_alloc(&p,1,1,0,&out)&&out==UINT64_MAX);
    assert(pmm64_init(&p,e,u,SMALL_WORDS,cap,&good,sizeof good,sizeof good,0,0));
    assert(!pmm64_alloc(&p,0,1,0,&out)&&!pmm64_alloc(&p,1,0,0,&out)&&
          !pmm64_alloc(&p,1,3,0,&out)&&!pmm64_alloc(&p,1,UINT64_C(1)<<63,0,&out)&&
          !pmm64_alloc(&p,UINT64_MAX,1,0,&out)&&out==UINT64_MAX);
    assert(!pmm64_free(&p,UINT64_MAX,1)&&!pmm64_free(&p,PMM64_LOW_RESERVED,1));
    assert(pmm64_alloc(&p,4,1,0,&out)&&out==PMM64_LOW_RESERVED);
    assert(!pmm64_free(&p,out+1,1)&&!pmm64_free(&p,out,5));
    stats(&p,8,4);
    assert(pmm64_free(&p,out,4));stats(&p,8,0);
    /* Failed reinitialization invalidates previous state. */
    assert(!pmm64_init(&p,e,u,SMALL_WORDS,cap,&bad,sizeof bad,sizeof bad,0,0));
    assert(!pmm64_check(&p));
    puts("PASS: malformed maps, overflow, aliasing, invalid allocation/free and atomic free rejection");
}
static uint32_t rng=0x12345678;
static uint32_t next_random(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static void test_stress(void)
{
    struct pmm64 p={0};uint64_t e[SMALL_WORDS],u[SMALL_WORDS];
    uint8_t model[SMALL_FRAMES]={0};
    struct extended_descriptor map[]={desc(7,0,SMALL_FRAMES,0),desc(11,380*P,7,0),
        desc(0,700*P,3,0)};
    assert(pmm64_init(&p,e,u,SMALL_WORDS,SMALL_FRAMES*P,map,sizeof map,sizeof map[0],0,0));
    for(unsigned i=0;i<SMALL_FRAMES;i++)if(!pmm64_is_managed(&p,i*P))model[i]=2;
    struct {uint64_t address,count;} active[128]={0};
    uint64_t used=0,managed=SMALL_FRAMES-256-7-3;
    for(unsigned t=0;t<20000;t++){
        unsigned slot=next_random()%128;
        if(active[slot].count){
            uint64_t first=active[slot].address/P,count=active[slot].count;
            assert(pmm64_free(&p,active[slot].address,count));
            for(uint64_t i=0;i<count;i++){assert(model[first+i]==1);model[first+i]=0;}
            active[slot].count=0;used-=count;
        }else{
            unsigned count=1+next_random()%12,alignment=1u<<(next_random()%5);
            unsigned limit=256+next_random()%(SMALL_FRAMES-255);
            unsigned expected=SMALL_FRAMES;
            for(unsigned f=0;f+count<=limit;f+=alignment){
                unsigned i=0;while(i<count&&!model[f+i])i++;
                if(i==count){expected=f;break;}
            }
            uint64_t out=UINT64_MAX;
            int ok=pmm64_alloc(&p,count,alignment,limit*P,&out);
            assert(ok==(expected!=SMALL_FRAMES));
            if(ok){
                assert(out==expected*P);
                for(unsigned i=0;i<count;i++){assert(model[expected+i]==0);model[expected+i]=1;}
                active[slot].address=out;active[slot].count=count;used+=count;
            }else assert(out==UINT64_MAX);
        }
        stats(&p,managed,used);
        if(t%97==0)for(unsigned f=0;f<SMALL_FRAMES;f++)
            assert(pmm64_is_allocated(&p,f*P)==(model[f]==1));
    }
    for(unsigned i=0;i<128;i++)if(active[i].count)
        assert(pmm64_free(&p,active[i].address,active[i].count));
    stats(&p,managed,0);
    puts("PASS: 20,000 deterministic randomized operations against independent reference model");
}
int main(void){test_map();test_high();test_invalid();test_stress();puts("PHASE 20 HOST PMM TEST PASS");return 0;}
