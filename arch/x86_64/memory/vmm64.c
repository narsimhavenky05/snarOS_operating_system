#include "vmm64.h"
#define PRESENT UINT64_C(1)
#define LARGE UINT64_C(128)
#define ADDRESS UINT64_C(0x000ffffffffff000)

static int canonical(uint64_t va)
{
    return va<UINT64_C(0x800000000000)||va>=UINT64_C(0xffff800000000000);
}
static unsigned index_at(uint64_t va,unsigned level){return (unsigned)((va>>(12+9*level))&511);}
static uint64_t *table(const struct vmm64 *v,unsigned i){return v->pool+(size_t)i*512;}
static int ready(const struct vmm64 *v){return v&&v->pool&&v->capacity&&v->capacity<=VMM64_POOL_PAGES&&v->busy[0];}
static int entry_table(const struct vmm64 *v,uint64_t entry,unsigned *i)
{
    uint64_t p=entry&ADDRESS;
    if(!(entry&PRESENT)||(entry&LARGE)||p<v->physical||
       p-v->physical>=(uint64_t)v->capacity*VMM64_PAGE)return 0;
    unsigned n=(unsigned)((p-v->physical)/VMM64_PAGE);
    if(!n||!v->busy[n])return 0;
    *i=n;return 1;
}
static void clear(uint64_t *p){for(unsigned j=0;j<512;j++)p[j]=0;}
static unsigned acquire(struct vmm64 *v)
{
    for(unsigned i=1;i<v->capacity;i++)if(!v->busy[i]){
        clear(table(v,i));v->busy[i]=1;v->used++;return i;
    }
    return 0;
}
static void release(struct vmm64 *v,unsigned i){v->busy[i]=0;v->used--;}
int vmm64_init(struct vmm64 *v,uint64_t *pool,uint64_t physical,unsigned pages,unsigned bits)
{
    if(!v)return 0;
    v->pool=0;v->capacity=0;v->used=0;
    if(!pool||((uintptr_t)pool&4095)||!physical||(physical&4095)||!pages||
       pages>VMM64_POOL_PAGES||bits<32||bits>52||
       physical>=(UINT64_C(1)<<bits)||
       (uint64_t)pages*VMM64_PAGE>(UINT64_C(1)<<bits)-physical)return 0;
    v->pool=pool;v->physical=physical;v->mask=((UINT64_C(1)<<bits)-1)&ADDRESS;
    v->capacity=pages;v->used=1;
    for(unsigned i=0;i<pages;i++){clear(table(v,i));v->busy[i]=0;}
    v->busy[0]=1;return 1;
}
int vmm64_map(struct vmm64 *v,uint64_t va,uint64_t pa,uint64_t bytes,uint64_t flags)
{
    if(!ready(v)||(bytes!=VMM64_PAGE&&bytes!=VMM64_LARGE)||
       !va||!canonical(va)||(va&(bytes-1))||(pa&(bytes-1))||
       (pa&~v->mask)||bytes-1> (v->mask|4095)-pa||
       (flags&~VMM64_PERMS)||((flags&VMM64_RW)&&!(flags&VMM64_NX)))return 0;
    unsigned leaf=bytes==VMM64_PAGE?0:1,at=0,created=0,children[3];
    uint64_t *parents[3];
    for(unsigned level=3;level>leaf;level--){
        uint64_t *slot=&table(v,at)[index_at(va,level)];
        if(*slot&PRESENT){
            if(!entry_table(v,*slot,&at))goto fail;
        }else{
            unsigned n=acquire(v);
            if(!n)goto fail;
            children[created]=n;parents[created++]=slot;
            *slot=(v->physical+(uint64_t)n*VMM64_PAGE)|PRESENT|VMM64_RW;
            at=n;
        }
    }
    uint64_t *slot=&table(v,at)[index_at(va,leaf)];
    if(*slot&PRESENT)goto fail;
    *slot=pa|flags|PRESENT|(leaf?LARGE:0);
    return 1;
fail:
    while(created){created--;*parents[created]=0;release(v,children[created]);}
    return 0;
}
int vmm64_translate(const struct vmm64 *v,uint64_t va,uint64_t *pa,uint64_t *flags,uint64_t *bytes)
{
    if(!ready(v)||!canonical(va)||!pa||!flags||!bytes)return 0;
    unsigned at=0;
    for(unsigned level=3;;level--){
        uint64_t e=table(v,at)[index_at(va,level)];
        if(!(e&PRESENT))return 0;
        if(!level||(level==1&&(e&LARGE))){
            uint64_t size=level?VMM64_LARGE:VMM64_PAGE;
            *pa=(e&v->mask&~(size-1))+(va&(size-1));*flags=e&VMM64_PERMS;*bytes=size;return 1;
        }
        if(!entry_table(v,e,&at))return 0;
    }
}
int vmm64_unmap(struct vmm64 *v,uint64_t va,uint64_t *pa)
{
    if(!ready(v)||!pa||!canonical(va)||(va&4095))return 0;
    unsigned at=0,child[3];uint64_t *parent[3];
    for(unsigned level=3;level;level--){
        uint64_t *slot=&table(v,at)[index_at(va,level)];
        if(!entry_table(v,*slot,&at))return 0;
        parent[3-level]=slot;child[3-level]=at;
    }
    uint64_t *slot=&table(v,at)[index_at(va,0)];
    if(!(*slot&PRESENT))return 0;
    *pa=*slot&v->mask;*slot=0;
    /* Detach empty ancestors. Active callers flush CR3 before reusing them. */
    for(unsigned depth=3;depth;depth--){
        unsigned i=child[depth-1],j;
        for(j=0;j<512;j++)if(table(v,i)[j]&PRESENT)break;
        if(j!=512)break;
        *parent[depth-1]=0;release(v,i);
    }
    return 1;
}
