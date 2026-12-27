#include "elf64_load.h"
#include "boot64.h"

struct ehdr {
    uint8_t ident[16];
    uint16_t type,machine;
    uint32_t version;
    uint64_t entry,phoff,shoff;
    uint32_t flags;
    uint16_t ehsize,phentsize,phnum,shentsize,shnum,shstrndx;
};
struct phdr {
    uint32_t type,flags;
    uint64_t offset,vaddr,paddr,filesz,memsz,align;
};
_Static_assert(sizeof(struct ehdr)==64 && sizeof(struct phdr)==56,"ELF ABI");

static void copy(void *dest,const void *src,size_t n)
{
    uint8_t *d=dest; const uint8_t *s=src;
    while(n--) *d++=*s++;
}
static void read_ph(const uint8_t *image,const struct ehdr *h,unsigned i,struct phdr *p)
{
    copy(p,image+h->phoff+(uint64_t)i*sizeof(*p),sizeof(*p));
}
int elf64_plan_image(const void *data,size_t n,struct elf64_plan *plan)
{
    struct ehdr h;
    struct phdr p,q;
    uint64_t end=0;
    int entry_ok=0, zero_start=0;
    const uint8_t *image=data;
    if(!data||!plan||n<sizeof(h)) return 0;
    copy(&h,image,sizeof(h));
    if(h.ident[0]!=0x7f||h.ident[1]!='E'||h.ident[2]!='L'||h.ident[3]!='F'||
       h.ident[4]!=2||h.ident[5]!=1||h.ident[6]!=1||h.type!=2||h.machine!=62||
       h.version!=1||h.ehsize!=sizeof(h)||h.phentsize!=sizeof(p)||!h.phnum||
       h.phnum>32||h.phoff<sizeof(h)||h.phoff>n||(uint64_t)h.phnum*sizeof(p)>n-h.phoff) return 0;
    for(unsigned i=0;i<h.phnum;i++){
        read_ph(image,&h,i,&p);
        if(p.type==0||p.type==0x6474e551) continue; /* NULL / GNU_STACK */
        if(p.type!=1||!p.memsz||p.filesz>p.memsz||p.offset>n||
           p.filesz>n-p.offset||p.vaddr>SNAROS_MAX_KERNEL||
           p.memsz>SNAROS_MAX_KERNEL-p.vaddr||p.paddr!=p.vaddr||
           p.align!=SNAROS_PAGE64||(p.offset%p.align)!=(p.vaddr%p.align)||
           (p.vaddr%SNAROS_PAGE64)||!(p.flags&4)||(p.flags&~7u)||
           ((p.flags&3)==3)) return 0;
        if(p.vaddr==0) zero_start=1;
        if(p.vaddr+p.memsz>end) end=p.vaddr+p.memsz;
        if((p.flags&1)&&h.entry>=p.vaddr&&h.entry-p.vaddr<p.filesz) entry_ok=1;
        for(unsigned j=0;j<i;j++){
            read_ph(image,&h,j,&q);
            if(q.type!=1)continue;
            uint64_t pe=(p.vaddr+p.memsz+4095)&~UINT64_C(4095);
            uint64_t qe=(q.vaddr+q.memsz+4095)&~UINT64_C(4095);
            if(p.vaddr<qe&&q.vaddr<pe)return 0;
        }
    }
    if(!zero_start||!entry_ok||!end)return 0;
    plan->span=(end+4095)&~UINT64_C(4095);
    plan->entry=h.entry;
    return 1;
}
int elf64_copy_image(const void *data,size_t n,void *target,size_t capacity)
{
    struct elf64_plan plan;
    struct ehdr h;
    struct phdr p;
    if(!target||!elf64_plan_image(data,n,&plan)||capacity<plan.span)return 0;
    const uint8_t *image=data;
    uint8_t *dest=target;
    for(size_t i=0;i<plan.span;i++)dest[i]=0;
    copy(&h,image,sizeof(h));
    for(unsigned i=0;i<h.phnum;i++){
        read_ph(image,&h,i,&p);
        if(p.type==1)copy(dest+p.vaddr,image+p.offset,p.filesz);
    }
    return 1;
}
