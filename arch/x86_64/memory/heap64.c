#include "heap64.h"

/* Total span includes header. requested==0 means free, otherwise it records
   the caller's requested length. Seal is an accidental-corruption check,
   not cryptographic authentication. Blocks are walked from trusted base. */
struct block { size_t span,prev,requested; uint64_t seal; };
_Static_assert(sizeof(struct block)==32,"heap header ABI");
#define H (sizeof(struct block))
#define MIN (H+HEAP64_ALIGN)
#define SEED UINT64_C(0xc340a5d9e8f1267b)
static uint64_t seal(const struct block *b)
{return SEED^(uintptr_t)b^b->span^(b->prev<<1)^(b->requested<<3);}
static void set(struct block *b,size_t span,size_t prev,size_t asked)
{b->span=span;b->prev=prev;b->requested=asked;b->seal=seal(b);}
static struct block *at(const struct heap64 *h,size_t off)
{return (struct block *)(void *)(h->base+off);}
static int sane(const struct heap64 *h)
{return h&&h->base&&h->grow&&h->capacity>=HEAP64_PAGE&&h->capacity<=HEAP64_CAPACITY&&
    !(h->capacity%HEAP64_PAGE)&&h->committed<=h->capacity&&!(h->committed%HEAP64_PAGE);}
int heap64_init(struct heap64 *h,void *base,size_t capacity,heap64_grow_fn grow,void *ctx)
{
    if(!h)return 0;
    h->base=0;
    if(!base||((uintptr_t)base&(HEAP64_PAGE-1))||capacity>HEAP64_CAPACITY||
       capacity<HEAP64_PAGE||capacity%HEAP64_PAGE||
       capacity>UINTPTR_MAX-(uintptr_t)base||!grow)return 0;
    h->base=base;h->capacity=capacity;h->committed=0;h->grow=grow;h->ctx=ctx;return 1;
}
int heap64_check(const struct heap64 *h,struct heap64_stats *out)
{
    if(!sane(h))return 0;
    struct heap64_stats s={h->committed,0,0,0,0};
    size_t off=0,prev=0;int lastfree=0;
    while(off<h->committed){
        if(h->committed-off<MIN)return 0;
        const struct block *b=at(h,off);
        if(b->span<MIN||b->span%HEAP64_ALIGN||b->span>h->committed-off||
           b->prev!=prev||b->requested>b->span-H||b->seal!=seal(b))return 0;
        if(b->requested){s.live_blocks++;s.live_bytes+=b->requested;lastfree=0;}
        else{
            if(lastfree)return 0;
            size_t n=b->span-H;s.free_bytes+=n;if(n>s.largest_free)s.largest_free=n;
            lastfree=1;
        }
        prev=b->span;off+=b->span;
    }
    if(out)*out=s;
    return 1;
}
static size_t needed(size_t n)
{
    if(!n||n>HEAP64_CAPACITY-H)return 0;
    return H+((n+HEAP64_ALIGN-1)&~(size_t)(HEAP64_ALIGN-1));
}
static void fix_next(struct heap64 *h,size_t off)
{
    struct block *b=at(h,off);size_t next=off+b->span;
    if(next<h->committed){struct block *q=at(h,next);set(q,q->span,b->span,q->requested);}
}
static void coalesce(struct heap64 *h,size_t off)
{
    struct block *b=at(h,off);
    if(b->prev){
        struct block *p=at(h,off-b->prev);
        if(!p->requested){off-=b->prev;set(p,p->span+b->span,p->prev,0);b=p;}
    }
    size_t next=off+b->span;
    if(next<h->committed){
        struct block *q=at(h,next);
        if(!q->requested)set(b,b->span+q->span,b->prev,0);
    }
    fix_next(h,off);
}
static int extend(struct heap64 *h,size_t target)
{
    size_t tail=0,last=0,off=0;
    while(off<h->committed){last=off;off+=at(h,off)->span;}
    if(h->committed&&!at(h,last)->requested)tail=at(h,last)->span;
    if(tail>=target)return 1;
    size_t delta=(target-tail+HEAP64_PAGE-1)&~(size_t)(HEAP64_PAGE-1);
    size_t room=h->capacity-h->committed;
    if(delta>room)return 0;
    if(delta<4*HEAP64_PAGE&&room>=4*HEAP64_PAGE)delta=4*HEAP64_PAGE;
    size_t old=h->committed;
    if(!h->grow(h->ctx,old,delta))return 0;
    h->committed+=delta;
    if(tail)set(at(h,last),tail+delta,at(h,last)->prev,0);
    else set(at(h,old),delta,old?at(h,last)->span:0,0);
    return 1;
}
static void *occupy(struct heap64 *h,size_t off,size_t span,size_t n,size_t want)
{
    struct block *b=at(h,off);size_t prev=b->prev;
    if(span-want>=MIN){
        set(b,want,prev,n);
        set(at(h,off+want),span-want,want,0);
        coalesce(h,off+want);
    }else{set(b,span,prev,n);fix_next(h,off);}
    return h->base+off+H;
}
void *heap64_alloc(struct heap64 *h,size_t n)
{
    size_t want=needed(n);
    if(!want||!heap64_check(h,0)||want>h->capacity)return 0;
    for(unsigned pass=0;pass<2;pass++){
        for(size_t off=0;off<h->committed;off+=at(h,off)->span){
            struct block *b=at(h,off);
            if(!b->requested&&b->span>=want)return occupy(h,off,b->span,n,want);
        }
        if(!pass&&!extend(h,want))return 0;
    }
    return 0;
}
static int locate(struct heap64 *h,void *p,size_t *pos)
{
    if(!p||!heap64_check(h,0))return 0;
    uintptr_t addr=(uintptr_t)p,base=(uintptr_t)h->base;
    if(addr<base||addr-base>=h->committed||(addr-base)%HEAP64_ALIGN)return 0;
    for(size_t off=0;off<h->committed;off+=at(h,off)->span){
        if(addr-base==off+H&&at(h,off)->requested){*pos=off;return 1;}
    }
    return 0;
}
int heap64_free(struct heap64 *h,void *p)
{
    if(!p)return 1;
    size_t off;
    if(!locate(h,p,&off))return 0;
    struct block *b=at(h,off);
    set(b,b->span,b->prev,0);coalesce(h,off);return 1;
}
void *heap64_calloc(struct heap64 *h,size_t count,size_t n)
{
    if(!n||count>SIZE_MAX/n)return 0;
    size_t len=count*n;unsigned char *p=heap64_alloc(h,len);
    if(p)for(size_t i=0;i<len;i++)p[i]=0;
    return p;
}
void *heap64_realloc(struct heap64 *h,void *p,size_t n)
{
    if(!p)return heap64_alloc(h,n);
    if(!n){heap64_free(h,p);return 0;}
    size_t off,want=needed(n);
    if(!want||!locate(h,p,&off))return 0;
    struct block *b=at(h,off);size_t old=b->requested,span=b->span,next=off+span;
    if(want<=span)return occupy(h,off,span,n,want);
    if(next<h->committed&&!at(h,next)->requested&&at(h,next)->span>=want-span)
        return occupy(h,off,span+at(h,next)->span,n,want);
    unsigned char *q=heap64_alloc(h,n);
    if(!q)return 0;
    for(size_t i=0;i<old;i++)q[i]=((unsigned char *)p)[i];
    if(!heap64_free(h,p))return 0; /* cannot fail unless corrupted */
    return q;
}
