#include "heap64.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static _Alignas(4096) unsigned char arena[1024*1024];
struct fixture {size_t committed;int fail;};
static int grow(void *ctx,size_t off,size_t bytes)
{
    struct fixture *f=ctx;
    assert(off==f->committed&&bytes&&!(bytes%4096)&&off+bytes<=sizeof arena);
    if(f->fail)return 0;
    memset(arena+off,0,bytes);f->committed+=bytes;return 1;
}
static void pattern(void *p,size_t n,unsigned seed){for(size_t i=0;i<n;i++)((unsigned char*)p)[i]=(unsigned char)(i+seed);}
static void verify(void *p,size_t n,unsigned seed){for(size_t i=0;i<n;i++)assert(((unsigned char*)p)[i]==(unsigned char)(i+seed));}
int main(void)
{
    struct heap64 h;struct heap64_stats s;struct fixture f={0,0};
    assert(!heap64_init(&h,arena+1,sizeof arena-1,grow,&f));
    assert(heap64_init(&h,arena,sizeof arena,grow,&f));
    assert(heap64_check(&h,&s)&&!s.committed);
    f.fail=1;assert(!heap64_alloc(&h,4096)&&!h.committed&&!f.committed);
    f.fail=0;
    unsigned char *a=heap64_alloc(&h,31),*b=heap64_alloc(&h,5000),*c=heap64_alloc(&h,97);
    assert(a&&b&&c&&!((uintptr_t)a%16)&&!((uintptr_t)b%16));
    pattern(a,31,42);pattern(b,5000,13);pattern(c,97,3);
    assert(!heap64_free(&h,a+16)&&!heap64_free(&h,arena+8));
    assert(!heap64_realloc(&h,a,SIZE_MAX)&&!heap64_calloc(&h,SIZE_MAX,8));verify(a,31,42);
    f.fail=1;size_t old=h.committed;
    assert(!heap64_realloc(&h,b,100000)&&old==h.committed);verify(b,5000,13);
    f.fail=0;
    unsigned char *q=heap64_realloc(&h,b,100000);assert(q&&q!=b);verify(q,5000,13);
    assert(heap64_realloc(&h,q,100)==q);verify(q,100,13);
    assert(heap64_free(&h,a)&&heap64_free(&h,q)&&heap64_free(&h,c));
    assert(!heap64_free(&h,c)&&heap64_free(&h,0));
    assert(heap64_check(&h,&s)&&!s.live_blocks&&s.largest_free==s.committed-32);
    unsigned char *z=heap64_calloc(&h,127,3);assert(z);for(size_t i=0;i<381;i++)assert(z[i]==0);
    /* Deliberate seal corruption detected without following an invalid span. */
    unsigned char *header=z-32;header[24]^=1;assert(!heap64_check(&h,0)&&!heap64_alloc(&h,8));header[24]^=1;
    assert(heap64_free(&h,z)&&heap64_check(&h,0));
    void *slot[96]={0};size_t n[96]={0};uint32_t seed=123;
    for(unsigned step=0;step<20000;step++){
        seed=seed*1664525+1013904223;unsigned i=(seed>>16)%96;
        size_t len=1+(seed&8191);unsigned action=(seed>>20)%3;
        if(slot[i]){
            verify(slot[i],n[i],i);
            if(action==0){assert(heap64_free(&h,slot[i]));slot[i]=0;n[i]=0;}
            else{
                void *r=heap64_realloc(&h,slot[i],len);
                if(r){verify(r,n[i]<len?n[i]:len,i);slot[i]=r;n[i]=len;pattern(r,len,i);}
                else verify(slot[i],n[i],i);
            }
        }else if((slot[i]=heap64_alloc(&h,len))){n[i]=len;pattern(slot[i],len,i);}
        assert(heap64_check(&h,&s)&&s.committed==f.committed);
        size_t bytes=0,count=0;
        for(unsigned j=0;j<96;j++)if(slot[j]){
            bytes+=n[j];count++;
            for(unsigned k=j+1;k<96;k++)if(slot[k]){
                uintptr_t x=(uintptr_t)slot[j],y=(uintptr_t)slot[k];
                assert(x+n[j]<=y||y+n[k]<=x);
            }
        }
        assert(bytes==s.live_bytes&&count==s.live_blocks);
    }
    for(unsigned i=0;i<96;i++)if(slot[i]){verify(slot[i],n[i],i);assert(heap64_free(&h,slot[i]));}
    assert(heap64_check(&h,&s)&&!s.live_blocks&&s.largest_free==s.committed-32);
    assert(!heap64_alloc(&h,sizeof arena));
    puts("PASS: heap alignment, transactional failed growth, overflow, calloc, realloc preservation, split/coalesce, corruption, invalid free, 20000 randomized operations");
}
