#include "pmm64.h"
#include "serial64.h"

/* Static, page-aligned bitmap storage belongs to the ELF RW/BSS allocation.
   Physical pages returned by PMM are not touched under firmware page tables. */
static _Alignas(4096) uint64_t eligible[PMM64_BITMAP_WORDS];
static _Alignas(4096) uint64_t allocated[PMM64_BITMAP_WORDS];
static struct pmm64 global_pmm;

static uint64_t cpu_limit(void)
{
    uint32_t a,b,c,d;
    __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"a"(0x80000000u),"c"(0));
    if(a<0x80000008u)return UINT64_C(1)<<32;
    __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"a"(0x80000008u),"c"(0));
    unsigned width=a&255u;
    if(width<32||width>52)return 0;
    return width<36?(UINT64_C(1)<<width):PMM64_MAX_BYTES;
}
struct pmm64 *pmm64_boot_state(void){return global_pmm.ready?&global_pmm:0;}
int pmm64_boot_init(const struct boot64 *b)
{
    global_pmm.ready=0;
    if(!b||b->descriptor_version!=1||!(b->flags&BOOT64_EXITED))return 0;
    uint64_t cap=cpu_limit();
    if(!cap)return 0;
    struct pmm64_region reserved[5]={
        {b->kernel_base,b->kernel_size},
        {b->stack_base,b->stack_size},
        {b->map_base,b->map_capacity},
        {(uint64_t)(uintptr_t)b,sizeof(*b)},
        {b->fb_base,(b->flags&BOOT64_FRAMEBUFFER)?b->fb_size:0}
    };
    if(!pmm64_init(&global_pmm,eligible,allocated,PMM64_BITMAP_WORDS,cap,
        (const void *)(uintptr_t)b->map_base,(size_t)b->map_size,(size_t)b->descriptor_size,
        reserved,sizeof reserved/sizeof reserved[0]))return 0;
    /* Assert every managed frame has been removed from each protected range. */
    for(unsigned i=0;i<sizeof reserved/sizeof reserved[0];i++){
        if(!reserved[i].bytes||reserved[i].base>=cap)continue;
        uint64_t start=reserved[i].base&~(PMM64_PAGE_SIZE-1);
        uint64_t end=reserved[i].base+reserved[i].bytes;
        if(end>cap)end=cap;
        for(uint64_t addr=start;addr<end;addr+=PMM64_PAGE_SIZE)
            if(pmm64_is_managed(&global_pmm,addr)){global_pmm.ready=0;return 0;}
    }
    if(!global_pmm.managed_frames||!pmm64_check(&global_pmm)){global_pmm.ready=0;return 0;}
    return 1;
}
static void field(const char *name,uint64_t value)
{
    serial64_write(name);serial64_write("0x");serial64_hex(value);serial64_write("\n");
}
int pmm64_boot_self_test(void)
{
    struct pmm64 *p=pmm64_boot_state();
    struct pmm64_stats before,after;
    if(!p||!pmm64_stats(p,&before)||before.free_frames<256||before.allocated_frames)return 0;
    uint64_t pages[256],a=UINT64_MAX;
    if(pmm64_alloc(p,0,1,0,&a)||a!=UINT64_MAX||
       pmm64_alloc(p,1,3,0,&a)||a!=UINT64_MAX||
       pmm64_alloc(p,UINT64_MAX,1,0,&a)||a!=UINT64_MAX||
       pmm64_alloc(p,1,1,PMM64_LOW_RESERVED,&a)||a!=UINT64_MAX||
       pmm64_free(p,0,1))return 0;
    for(unsigned i=0;i<256;i++){
        if(!pmm64_alloc(p,1,1,0,&pages[i])||!pmm64_is_allocated(p,pages[i])||
           pages[i]<PMM64_LOW_RESERVED||(i&&pages[i]<=pages[i-1]))return 0;
    }
    if(!pmm64_stats(p,&after)||after.allocated_frames!=256||
       after.free_frames!=before.free_frames-256)return 0;
    for(unsigned i=0;i<256;i+=2){
        if(!pmm64_free(p,pages[i],1)||pmm64_free(p,pages[i],1))return 0;
    }
    /* First-fit reuses exactly the freed even-indexed pages; odd ones remain owned. */
    for(unsigned i=0;i<256;i+=2){
        if(!pmm64_alloc(p,1,1,0,&a)||a!=pages[i]||
           !pmm64_is_allocated(p,pages[i+1]))return 0;
    }
    for(unsigned i=0;i<256;i++)if(!pmm64_free(p,pages[i],1))return 0;
    if(!pmm64_alloc(p,8,8,0,&a)||(a&(8*PMM64_PAGE_SIZE-1)))return 0;
    for(unsigned i=0;i<8;i++)
        if(!pmm64_is_allocated(p,a+i*PMM64_PAGE_SIZE))return 0;
    if(pmm64_free(p,a+1,1)||pmm64_free(p,a,UINT64_MAX)||!pmm64_free(p,a,8)||
       pmm64_free(p,a,8)||!pmm64_check(p)||!pmm64_stats(p,&after)||
       after.managed_frames!=before.managed_frames||
       after.free_frames!=before.free_frames||after.allocated_frames)return 0;
    field("SNAROS P20 PMM LIMIT BYTES ",after.limit_bytes);
    field("SNAROS P20 PMM MANAGED FRAMES ",after.managed_frames);
    field("SNAROS P20 PMM FREE FRAMES ",after.free_frames);
    field("SNAROS P20 PMM ALLOCATED FRAMES ",after.allocated_frames);
    serial64_write("SNAROS P20 PMM STRESS OK\n");
    return 1;
}
