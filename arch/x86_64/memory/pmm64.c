#include "pmm64.h"

static uint64_t min64(uint64_t a,uint64_t b){return a<b?a:b;}
/* Half-open bit range within a single 64-bit word. No shift by 64. */
static uint64_t mask(unsigned lo,unsigned hi)
{
    uint64_t upper=hi==64?UINT64_MAX:(UINT64_C(1)<<hi)-1;
    return upper&(UINT64_MAX<<lo);
}
static void set_range(uint64_t *bitmap,uint64_t first,uint64_t end,int set)
{
    while(first<end){
        uint64_t word=first/64,next=min64(end,(word+1)*64);
        uint64_t m=mask((unsigned)(first%64),(unsigned)(next-word*64));
        if(set)bitmap[word]|=m;
        else bitmap[word]&=~m;
        first=next;
    }
}
static unsigned count_bits(uint64_t x)
{
    unsigned n=0;
    while(x){x&=x-1;n++;}
    return n;
}
static void read_descriptor(const uint8_t *src,struct boot64_descriptor *d)
{
    uint8_t *dest=(uint8_t *)d;
    for(size_t i=0;i<sizeof(*d);i++)dest[i]=src[i];
}
static int descriptor_ok(const struct boot64_descriptor *d)
{
    return !(d->physical_start&(PMM64_PAGE_SIZE-1))&&d->pages&&
        d->pages<=(UINT64_MAX-d->physical_start)/PMM64_PAGE_SIZE;
}
static int available(const struct boot64_descriptor *d)
{
    return d->type==PMM64_EFI_CONVENTIONAL&&!(d->attribute&PMM64_EFI_RUNTIME);
}
static int range_overlap(uintptr_t a,size_t an,uintptr_t b,size_t bn)
{
    if(a>UINTPTR_MAX-an||b>UINTPTR_MAX-bn)return 1;
    return a<b+bn&&b<a+an;
}
int pmm64_init(struct pmm64 *p,uint64_t *eligible,uint64_t *allocated,
    size_t bitmap_words,uint64_t limit_bytes,const void *raw,size_t bytes,
    size_t stride,const struct pmm64_region *reserved,size_t reserved_count)
{
    if(!p)return 0;
    p->ready=0;
    if(!eligible||!allocated||!raw||!limit_bytes||
       limit_bytes>PMM64_MAX_BYTES||(limit_bytes&(PMM64_PAGE_SIZE-1))||
       !bytes||bytes>SNAROS_MAP_PAGES*SNAROS_PAGE64||
       stride<sizeof(struct boot64_descriptor)||(stride&7)||bytes%stride||
       (reserved_count&&!reserved)||reserved_count>64)return 0;
    uint64_t limit=limit_bytes/PMM64_PAGE_SIZE,words=(limit+63)/64;
    if(words>bitmap_words||((uintptr_t)eligible%_Alignof(uint64_t))||
       ((uintptr_t)allocated%_Alignof(uint64_t)))return 0;
    size_t bitmap_bytes=(size_t)words*sizeof(uint64_t);
    uintptr_t a=(uintptr_t)eligible,b=(uintptr_t)allocated,r=(uintptr_t)raw;
    if(range_overlap(a,bitmap_bytes,b,bitmap_bytes)||
       range_overlap(a,bitmap_bytes,r,bytes)||range_overlap(b,bitmap_bytes,r,bytes)||
       range_overlap(a,bitmap_bytes,(uintptr_t)p,sizeof(*p))||
       range_overlap(b,bitmap_bytes,(uintptr_t)p,sizeof(*p))||
       (reserved_count&&(range_overlap(a,bitmap_bytes,(uintptr_t)reserved,reserved_count*sizeof(*reserved))||
                        range_overlap(b,bitmap_bytes,(uintptr_t)reserved,reserved_count*sizeof(*reserved)))))
        return 0;
    const uint8_t *map=raw;
    /* Validate every descriptor and reservation before initializing maps. */
    for(size_t off=0;off<bytes;off+=stride){
        struct boot64_descriptor d;
        read_descriptor(map+off,&d);
        if(!descriptor_ok(&d))return 0;
    }
    for(size_t i=0;i<reserved_count;i++)
        if(reserved[i].bytes>UINT64_MAX-reserved[i].base)return 0;
    for(uint64_t i=0;i<words;i++){eligible[i]=0;allocated[i]=0;}
    /* An overlapping reserved descriptor always wins, irrespective of order. */
    for(unsigned pass=0;pass<2;pass++){
        for(size_t off=0;off<bytes;off+=stride){
            struct boot64_descriptor d;
            read_descriptor(map+off,&d);
            int usable=available(&d);
            if((pass==0)!=usable)continue;
            uint64_t first=d.physical_start/PMM64_PAGE_SIZE;
            if(first>=limit)continue;
            uint64_t end=min64(limit,first+d.pages);
            set_range(eligible,first,end,usable);
        }
    }
    set_range(eligible,0,min64(limit,PMM64_LOW_RESERVED/PMM64_PAGE_SIZE),0);
    /* Explicit reservations are rounded outwards, so partial pages are safe. */
    for(size_t i=0;i<reserved_count;i++){
        uint64_t start=reserved[i].base,length=reserved[i].bytes;
        if(!length||start>=limit_bytes)continue;
        uint64_t end=min64(limit_bytes,start+length);
        uint64_t first=start/PMM64_PAGE_SIZE,last=(end+PMM64_PAGE_SIZE-1)/PMM64_PAGE_SIZE;
        set_range(eligible,first,last,0);
    }
    uint64_t managed=0,scan=0;
    for(uint64_t i=0;i<words;i++){
        if(eligible[i])scan=min64(limit,(i+1)*64);
        managed+=count_bits(eligible[i]);
    }
    p->eligible=eligible;p->allocated=allocated;p->limit_frames=limit;
    p->scan_frames=scan;p->words=words;p->managed_frames=managed;p->allocated_frames=0;
    p->ready=1;
    return 1;
}
/* Return the next free/blocked frame or end; skip entire bitmap words. */
static uint64_t next_frame(const struct pmm64 *p,uint64_t first,uint64_t end,int want_free)
{
    while(first<end){
        uint64_t word=first/64,next=min64(end,(word+1)*64);
        uint64_t free_bits=p->eligible[word]&~p->allocated[word];
        uint64_t bits=(want_free?free_bits:~free_bits)&
            mask((unsigned)(first%64),(unsigned)(next-word*64));
        if(bits)return word*64+(unsigned)__builtin_ctzll(bits);
        first=next;
    }
    return end;
}
int pmm64_alloc(struct pmm64 *p,uint64_t count,uint64_t alignment,uint64_t ceiling,uint64_t *out)
{
    if(!p||!p->ready||!out||!count||!alignment||(alignment&(alignment-1))||
       alignment>p->limit_frames||p->allocated_frames>p->managed_frames||
       count>p->managed_frames-p->allocated_frames)return 0;
    uint64_t end=p->scan_frames;
    if(ceiling)end=min64(end,ceiling/PMM64_PAGE_SIZE);
    uint64_t first=0;
    while(first<end&&count<=end-first){
        uint64_t candidate=next_frame(p,first,end,1);
        candidate=(candidate+alignment-1)&~(alignment-1);
        if(candidate>=end||count>end-candidate)return 0;
        uint64_t blocked=next_frame(p,candidate,candidate+count,0);
        if(blocked==candidate+count){
            set_range(p->allocated,candidate,blocked,1);
            p->allocated_frames+=count;
            *out=candidate*PMM64_PAGE_SIZE;
            return 1;
        }
        first=blocked+1;
    }
    return 0;
}
static int bit(const uint64_t *bitmap,uint64_t f)
{
    return (int)((bitmap[f/64]>>(f%64))&1u);
}
int pmm64_is_managed(const struct pmm64 *p,uint64_t address)
{
    return p&&p->ready&&!(address&(PMM64_PAGE_SIZE-1))&&
        address/PMM64_PAGE_SIZE<p->limit_frames&&bit(p->eligible,address/PMM64_PAGE_SIZE);
}
int pmm64_is_allocated(const struct pmm64 *p,uint64_t address)
{
    return pmm64_is_managed(p,address)&&bit(p->allocated,address/PMM64_PAGE_SIZE);
}
int pmm64_free(struct pmm64 *p,uint64_t address,uint64_t count)
{
    if(!p||!p->ready||!count||(address&(PMM64_PAGE_SIZE-1))||
       count>p->allocated_frames)return 0;
    uint64_t start=address/PMM64_PAGE_SIZE;
    if(start>=p->limit_frames||count>p->limit_frames-start)return 0;
    uint64_t end=start+count;
    /* Validate the entire run before clearing a single bit. */
    for(uint64_t first=start;first<end;){
        uint64_t word=first/64,next=min64(end,(word+1)*64);
        uint64_t m=mask((unsigned)(first%64),(unsigned)(next-word*64));
        if(((p->eligible[word]&p->allocated[word])&m)!=m)return 0;
        first=next;
    }
    set_range(p->allocated,start,end,0);
    p->allocated_frames-=count;
    return 1;
}
int pmm64_stats(const struct pmm64 *p,struct pmm64_stats *out)
{
    if(!p||!p->ready||!out||p->allocated_frames>p->managed_frames)return 0;
    out->limit_bytes=p->limit_frames*PMM64_PAGE_SIZE;
    out->managed_frames=p->managed_frames;
    out->allocated_frames=p->allocated_frames;
    out->free_frames=p->managed_frames-p->allocated_frames;
    return 1;
}
int pmm64_check(const struct pmm64 *p)
{
    if(!p||!p->ready||!p->eligible||!p->allocated||!p->limit_frames||p->limit_frames>PMM64_MAX_FRAMES||
       p->words!=(p->limit_frames+63)/64||p->scan_frames>p->limit_frames||
       p->allocated_frames>p->managed_frames)return 0;
    uint64_t managed=0,allocated=0,scan=0;
    for(uint64_t i=0;i<p->words;i++){
        uint64_t e=p->eligible[i],a=p->allocated[i];
        unsigned end=(unsigned)min64(64,p->limit_frames-i*64);
        if((a&~e)||(e&~mask(0,end))||(i<PMM64_LOW_RESERVED/PMM64_PAGE_SIZE/64&&e))return 0;
        if(e)scan=min64(p->limit_frames,(i+1)*64);
        managed+=count_bits(e);allocated+=count_bits(a);
    }
    return managed==p->managed_frames&&allocated==p->allocated_frames&&scan==p->scan_frames;
}
