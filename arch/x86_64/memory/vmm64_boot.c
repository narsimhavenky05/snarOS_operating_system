#include "vmm64.h"
#include "pmm64.h"
#include "serial64.h"
#include "heap64.h"

/* Permanently reserved loader-owned BSS. No physical frame dereferences until
   the new direct map is live. One CPU, IF=0, no runtime firmware calls. */
static _Alignas(4096) uint64_t table_pool[VMM64_POOL_PAGES][512];
static struct vmm64 kernel_vmm;
static uint64_t stack_low,stack_high;
static volatile uint64_t fault_at,fault_ip,fault_resume,fault_error;
static volatile unsigned armed,completed;
static int active;
extern void vmm64_probe_read(uint64_t);
extern void vmm64_probe_write(uint64_t,uint64_t);
extern void vmm64_probe_nx(uint64_t);

static uint64_t cr3(void){uint64_t a;__asm__ volatile("mov %%cr3,%0":"=r"(a));return a;}
static void reload(void){__asm__ volatile("mov %0,%%cr3"::"r"(kernel_vmm.physical):"memory");}
static void invalidate(uint64_t va){__asm__ volatile("invlpg (%0)"::"r"(va):"memory");}
static uint64_t flags64(void){uint64_t x;__asm__ volatile("pushfq; popq %0":"=r"(x)::"memory");return x;}
static uint64_t rdmsr(uint32_t n)
{
    uint32_t lo,hi;__asm__ volatile("rdmsr":"=a"(lo),"=d"(hi):"c"(n));
    return ((uint64_t)hi<<32)|lo;
}
static void wrmsr(uint32_t n,uint64_t x)
{
    __asm__ volatile("wrmsr"::"c"(n),"a"((uint32_t)x),"d"((uint32_t)(x>>32)):"memory");
}
static void cpuid(uint32_t leaf,uint32_t *a,uint32_t *d)
{
    uint32_t b,c;
    __asm__ volatile("cpuid":"=a"(*a),"=b"(b),"=c"(c),"=d"(*d):"0"(leaf),"2"(0));
}
static void field(const char *name,uint64_t value)
{
    serial64_write(name);serial64_write("0x");serial64_hex(value);serial64_write("\n");
}
static int map_range(uint64_t first,uint64_t end,uint64_t flags,int huge)
{
    if(!first||(first&4095)||(end&4095)||end<=first||end>UINT64_C(0x800000000000))return 0;
    for(uint64_t at=first;at<end;){
        uint64_t size=huge&&!(at&(VMM64_LARGE-1))&&end-at>=VMM64_LARGE?VMM64_LARGE:VMM64_PAGE;
        if(!vmm64_map(&kernel_vmm,at,at,size,flags))return 0;
        at+=size;
    }
    return 1;
}
static int check_mapping(uint64_t va,uint64_t wanted,uint64_t flags)
{
    uint64_t pa,f,size;
    return vmm64_translate(&kernel_vmm,va,&pa,&f,&size)&&pa==wanted&&f==flags;
}
static int mapped(uint64_t va)
{
    uint64_t a,b,c;return vmm64_translate(&kernel_vmm,va,&a,&b,&c);
}
static int map_live(uint64_t va,uint64_t pa,uint64_t flags)
{
    if(!vmm64_on_kernel_root()||!vmm64_map(&kernel_vmm,va,pa,VMM64_PAGE,flags))return 0;
    invalidate(va);return 1;
}
static int unmap_live(uint64_t va,uint64_t expected)
{
    uint64_t pa;
    if(!vmm64_on_kernel_root()||!vmm64_unmap(&kernel_vmm,va,&pa))return 0;
    /* Full local flush also invalidates paging-structure caches before reuse. */
    reload();return pa==expected;
}
int vmm64_boot_init(const struct boot64 *b)
{
    uint32_t a,d;uint64_t cr0,cr4,uc=0,pat;
    const uint64_t rw=VMM64_RW|VMM64_NX;
    struct pmm64 *p=pmm64_boot_state();
    if(active||!b||!p||(flags64()&0x600))return 0;
    cpuid(1,&a,&d);
    if(!(d&(1u<<16)))return 0; /* PAT */
    cpuid(0x80000000,&a,&d);
    if(a<0x80000001u)return 0;
    unsigned bits=32;
    if(a>=0x80000008u){cpuid(0x80000008,&a,&d);bits=a&255;}
    cpuid(0x80000001,&a,&d);
    if(!(d&(1u<<20))||bits<32||bits>52)return 0; /* NX */
    __asm__ volatile("mov %%cr0,%0; mov %%cr4,%1":"=r"(cr0),"=r"(cr4));
    if(cr4&((UINT64_C(1)<<17)|(UINT64_C(1)<<12)))return 0; /* PCID/LA57 unsupported */
    pat=rdmsr(0x277);
    if((pat&255)!=6)return 0; /* normal cacheable RAM uses PAT slot 0 = WB */
    unsigned i;
    for(i=0;i<4;i++)if(((pat>>(8*i))&255)==0){uc=(uint64_t)i<<3;break;}
    if((b->flags&BOOT64_FRAMEBUFFER)&&i==4)return 0;
    serial64_write("SNAROS P21 NX PAT FEATURES OK\n");
    uint64_t text,rodata,data,end;
    __asm__ volatile("leaq __kernel_text_start(%%rip),%0; leaq __kernel_rodata_start(%%rip),%1; leaq __kernel_data_start(%%rip),%2; leaq __kernel_end(%%rip),%3"
        :"=r"(text),"=r"(rodata),"=r"(data),"=r"(end));
    if(text!=b->kernel_base||end!=b->kernel_base+b->kernel_size||
       text>=rodata||rodata>=data||data>=end)return 0;
    uint64_t pool=(uintptr_t)table_pool;
    if(!cpu64_range_contains(data,end,pool,sizeof table_pool)||
       !vmm64_init(&kernel_vmm,&table_pool[0][0],pool,VMM64_POOL_PAGES,bits))return 0;
    if(!map_range(text,rodata,0,0)||!map_range(rodata,data,VMM64_NX,0)||
       !map_range(data,end,rw,0))return 0;
    serial64_write("SNAROS P21 KERNEL PERMISSIONS OK\n");
    stack_low=b->stack_base;stack_high=stack_low+b->stack_size;
    uint64_t boot_low=(uintptr_t)b&~UINT64_C(4095);
    uint64_t boot_end=((uintptr_t)b+sizeof *b+4095)&~UINT64_C(4095);
    if(!map_range(stack_low,stack_high,rw,0)||
       !map_range(b->map_base,b->map_base+b->map_capacity,VMM64_NX,0)||
       !map_range(boot_low,boot_end,VMM64_NX,0))return 0;
    if(b->flags&BOOT64_FRAMEBUFFER){
        uint64_t first=b->fb_base&~UINT64_C(4095),last=(b->fb_base+b->fb_size+4095)&~UINT64_C(4095);
        if(!map_range(first,last,rw|uc,0))return 0;
    }
    serial64_write("SNAROS P21 BOOT RANGES OK\n");
    /* Only PMM-eligible RAM: exclude reserved memory, runtime firmware,
       holes and low addresses. Allocated PMM frames retain identity mapping. */
    for(uint64_t frame=0;frame<p->scan_frames;){
        if(!pmm64_is_managed(p,frame*VMM64_PAGE)){frame++;continue;}
        uint64_t start=frame++;
        while(frame<p->scan_frames&&pmm64_is_managed(p,frame*VMM64_PAGE))frame++;
        if(!map_range(start*VMM64_PAGE,frame*VMM64_PAGE,rw,1))return 0;
    }
    serial64_write("SNAROS P21 DIRECT MAP OK\n");
    uint64_t rsp;
    __asm__ volatile("mov %%rsp,%0":"=r"(rsp));
    if(!check_mapping(text,text,0)||!check_mapping(rodata,rodata,VMM64_NX)||
       !check_mapping(data,data,rw)||!check_mapping(end-1,end-1,rw)||
       !check_mapping(pool,pool,rw)||!check_mapping(pool+sizeof table_pool-1,pool+sizeof table_pool-1,rw)||
       !cpu64_range_contains(stack_low,stack_high,rsp,1)||!check_mapping(rsp,rsp,rw)||
       !check_mapping((uintptr_t)b,(uintptr_t)b,VMM64_NX)||mapped(0)||mapped(VMM64_TEST_VA))return 0;
    field("SNAROS P21 ROOT ",pool);
    field("SNAROS P21 TABLE PAGES ",kernel_vmm.used);
    serial64_write("SNAROS P21 TABLES READY\n");
    /* Flush firmware global translations before selecting our non-global root. */
    wrmsr(0xc0000080,rdmsr(0xc0000080)|(UINT64_C(1)<<11));
    cr4&=~(UINT64_C(1)<<7);
    __asm__ volatile("mov %0,%%cr4"::"r"(cr4):"memory");
    reload();
    cr0|=UINT64_C(1)<<16;
    __asm__ volatile("mov %0,%%cr0"::"r"(cr0):"memory");
    __asm__ volatile("mov %%cr0,%0; mov %%cr4,%1":"=r"(cr0),"=r"(cr4));
    if(cr3()!=pool||!(cr0&(UINT64_C(1)<<16))||
       !(rdmsr(0xc0000080)&(UINT64_C(1)<<11))||(cr4&(UINT64_C(1)<<7)))return 0;
    active=1;
    serial64_write("SNAROS P21 CR3 NX WP OK\n");
    return 1;
}
int vmm64_handle_fault(struct cpu64_frame *f)
{
    uint64_t cr2;
    __asm__ volatile("mov %%cr2,%0":"=r"(cr2));
    unsigned want=armed;
    if(!active||!want||f->vector!=14||cr2!=fault_at||f->rip!=fault_ip||
       f->error!=fault_error||(uint16_t)f->cs!=CPU64_CODE_SELECTOR||
       (uint16_t)f->ss!=CPU64_DATA_SELECTOR||(f->rflags&0x602)!=2||
       !cpu64_range_contains(stack_low,stack_high,(uintptr_t)f,sizeof *f)||
       !cpu64_range_contains(stack_low,stack_high,f->rsp,1))return 0;
    f->rip=fault_resume;completed=want;armed=0;return 1;
}
static int probe(unsigned which,uint64_t va)
{
    uint64_t ip,resume,err;
    if(which==1){
        __asm__ volatile("leaq vmm64_read_fault(%%rip),%0; leaq vmm64_read_resume(%%rip),%1":"=r"(ip),"=r"(resume));
        err=0;
    }else if(which==2){
        __asm__ volatile("leaq vmm64_write_fault(%%rip),%0; leaq vmm64_write_resume(%%rip),%1":"=r"(ip),"=r"(resume));
        err=3;
    }else{
        ip=va;__asm__ volatile("leaq vmm64_nx_resume(%%rip),%0":"=r"(resume));err=17;
    }
    completed=0;fault_at=va;fault_ip=ip;fault_resume=resume;fault_error=err;armed=which;
    if(which==1)vmm64_probe_read(va);
    else if(which==2)vmm64_probe_write(va,0);
    else vmm64_probe_nx(va);
    return !armed&&completed==which;
}
int vmm64_boot_self_test(void)
{
    struct pmm64 *p=pmm64_boot_state();
    struct pmm64_stats before,after;
    uint64_t x,y,va=VMM64_TEST_VA;
    unsigned used=kernel_vmm.used;
    const uint64_t rw=VMM64_RW|VMM64_NX;
    if(!active||!pmm64_stats(p,&before)||!pmm64_alloc(p,1,1,0,&x)||
       !pmm64_alloc(p,1,1,0,&y)||x==y||
       !check_mapping(x,x,rw)||!check_mapping(y,y,rw))return 0;
    volatile uint64_t *alias=(volatile uint64_t *)(uintptr_t)va;
    volatile uint64_t *px=(volatile uint64_t *)(uintptr_t)x,*py=(volatile uint64_t *)(uintptr_t)y;
    *px=UINT64_C(0x11223344556677c3);*py=UINT64_C(0x123456789abcdef0);
    if(!map_live(va,x,rw)||*alias!=*px||!check_mapping(va+27,x+27,rw))return 0;
    *alias=UINT64_C(0xcafe9378776655c3);
    if(*px!=UINT64_C(0xcafe9378776655c3)||!unmap_live(va,x)||mapped(va)||
       !map_live(va,y,rw)||*alias!=*py||!unmap_live(va,y)||mapped(va))return 0;
    serial64_write("SNAROS P21 ALIAS TLB OK\n");
    if(!probe(1,va))return 0;
    serial64_write("SNAROS P21 NOT PRESENT FAULT OK\n");
    if(!map_live(va,x,VMM64_NX)||!probe(2,va)||*px!=UINT64_C(0xcafe9378776655c3))return 0;
    serial64_write("SNAROS P21 WRITE PROTECT FAULT OK\n");
    if(!probe(3,va)||!unmap_live(va,x)||mapped(va))return 0;
    serial64_write("SNAROS P21 NX FAULT OK\n");
    if(kernel_vmm.used!=used||!pmm64_free(p,x,1)||!pmm64_free(p,y,1)||
       !pmm64_check(p)||!pmm64_stats(p,&after)||before.free_frames!=after.free_frames||
       before.allocated_frames!=after.allocated_frames)return 0;
    serial64_write("SNAROS P21 FRAME AND TABLE RECLAIM OK\n");
    return 1;
}
void vmm64_run_fatal_test(void)
{
    serial64_write("SNAROS P21 FATAL PAGE FAULT\n");
    vmm64_probe_read(VMM64_FATAL_VA);
    serial64_write("SNAROS P18 FAIL P21 FATAL TEST RETURNED\n");halt64();
}

/* Heap backing pages have exactly one high-half heap alias and their existing
   PMM direct alias, both RW/NX. Caller runs with interrupts disabled. */
static size_t heap_committed;
static size_t last_rolled_back;
static uint64_t heap_frames[HEAP64_CAPACITY/4096];
static __attribute__((noreturn)) void backing_failure(void)
{
    serial64_write("SNAROS P18 FAIL P22 VMM ROLLBACK\n");halt64();
}
static int heap_extend_internal(size_t offset,size_t bytes,size_t fail_at)
{
    struct pmm64 *p=pmm64_boot_state();
    const uint64_t rw=VMM64_RW|VMM64_NX;
    if(!active||!p||(flags64()&512)||offset!=heap_committed||!bytes||
       (bytes&4095)||offset>HEAP64_CAPACITY||bytes>HEAP64_CAPACITY-offset)return 0;
    size_t i=0;
    last_rolled_back=0;
    for(;i<bytes;i+=4096){
        if(i==fail_at)break; /* deterministic boot-only rollback rehearsal */
        uint64_t physical,va=HEAP64_BASE+offset+i;
        if(mapped(va)||!pmm64_alloc(p,1,1,0,&physical))break;
        if(!check_mapping(physical,physical,rw)||!map_live(va,physical,rw)){
            if(!pmm64_free(p,physical,1))backing_failure();
            break;
        }
        heap_frames[(offset+i)/4096]=physical;
        volatile uint64_t *dst=(volatile uint64_t *)(uintptr_t)va;
        for(size_t k=0;k<4096/sizeof(uint64_t);k++)dst[k]=0;
    }
    if(i!=bytes){
        last_rolled_back=i;
        while(i){
            i-=4096;size_t index=(offset+i)/4096;
            uint64_t pa=heap_frames[index];
            if(!unmap_live(HEAP64_BASE+offset+i,pa)||!pmm64_free(p,pa,1))backing_failure();
            heap_frames[index]=0;
        }
        return 0;
    }
    heap_committed+=bytes;return 1;
}
int vmm64_heap_extend(size_t offset,size_t bytes)
{return heap_extend_internal(offset,bytes,SIZE_MAX);}
int vmm64_heap_rollback_self_test(void)
{
    struct pmm64 *p=pmm64_boot_state();struct pmm64_stats before,after;
    unsigned used=kernel_vmm.used;
    if(!active||heap_committed||!pmm64_stats(p,&before))return 0;
    if(heap_extend_internal(0,4*4096,2*4096))return 0;
    if(last_rolled_back!=2*4096||heap_committed||kernel_vmm.used!=used||!pmm64_stats(p,&after)||!pmm64_check(p)||
       before.free_frames!=after.free_frames||before.allocated_frames!=after.allocated_frames)return 0;
    for(unsigned i=0;i<4;i++)if(heap_frames[i]||mapped(HEAP64_BASE+i*4096))return 0;
    return 1;
}
int vmm64_heap_check(size_t committed)
{
    struct pmm64 *p=pmm64_boot_state();
    if(!active||!p||committed!=heap_committed||committed>HEAP64_CAPACITY||(committed&4095))return 0;
    for(size_t i=0;i<committed/4096;i++){
        uint64_t pa=heap_frames[i];
        if(!pmm64_is_allocated(p,pa)||!check_mapping(HEAP64_BASE+i*4096,pa,VMM64_RW|VMM64_NX))return 0;
        for(size_t j=0;j<i;j++)if(heap_frames[j]==pa)return 0;
    }
    return !mapped(HEAP64_BASE+committed);
}
int vmm64_map_mmio(uint64_t va,uint64_t physical)
{
    struct pmm64 *p=pmm64_boot_state();
    if((va!=VMM64_LAPIC_VA&&va!=VMM64_HPET_VA&&!(va>=VMM64_STORAGE_VA&&va<VMM64_STORAGE_VA+VMM64_STORAGE_PAGES*4096&&!(va&4095))&&!(va>=VMM64_IOAPIC_VA&&va<VMM64_IOAPIC_VA+8*4096&&!(va&4095)))||
       !active||!p||(flags64()&512)||!physical||(physical&4095)||
       pmm64_is_managed(p,physical)||mapped(physical)||mapped(va))return 0;
    uint64_t pat=rdmsr(0x277),uc=0;
    unsigned i;
    for(i=0;i<4;i++)if(((pat>>(8*i))&255)==0){uc=(uint64_t)i<<3;break;}
    if(i==4)return 0;
    uint64_t perms=VMM64_RW|VMM64_NX|uc;
    return map_live(va,physical,perms)&&check_mapping(va,physical,perms);
}

int vmm64_map_lapic(uint64_t physical){return vmm64_map_mmio(VMM64_LAPIC_VA,physical);}
static uint64_t task_frames[8][4];
int vmm64_task_stack(unsigned slot,uint64_t *low,uint64_t *high)
{
    struct pmm64 *p=pmm64_boot_state();uint64_t frames[4],base=VMM64_TASK_VA+slot*VMM64_TASK_SLOT;
    if(!active||!p||slot>=8||!low||!high||(flags64()&512)||mapped(base))return 0;
    for(unsigned j=1;j<=4;j++)if(mapped(base+j*4096))return 0;
    unsigned i=0;for(;i<4;i++){
        if(!pmm64_alloc(p,1,1,0,&frames[i]))break;
        if(!map_live(base+(i+1)*4096,frames[i],VMM64_RW|VMM64_NX)){
            if(!pmm64_free(p,frames[i],1))backing_failure();
            break;
        }
        volatile uint64_t *dst=(void *)(uintptr_t)(base+(i+1)*4096);
        for(unsigned j=0;j<512;j++)dst[j]=0;
    }
    if(i!=4){while(i){i--;if(!unmap_live(base+(i+1)*4096,frames[i])||!pmm64_free(p,frames[i],1))backing_failure();}return 0;}
    for(unsigned j=0;j<4;j++)task_frames[slot][j]=frames[j];
    *low=base+4096;*high=base+VMM64_TASK_SLOT;return !mapped(base);
}

int vmm64_task_release(unsigned slot)
{
    struct pmm64 *p=pmm64_boot_state();
    if(!p||slot>=8||!task_frames[slot][0]||(flags64()&512))return 0;
    uint64_t base=VMM64_TASK_VA+slot*VMM64_TASK_SLOT;
    for(unsigned j=0;j<4;j++){
        uint64_t pa=task_frames[slot][j];
        if(!unmap_live(base+(j+1)*4096,pa)||!pmm64_free(p,pa,1))backing_failure();
        task_frames[slot][j]=0;
    }
    return !mapped(base)&&!mapped(base+4096);
}

/* Process roots share supervisor subtrees; only slot 1 is private.
   Scheduler calls under IF=0, before IRETQ. No PCID/global entries. */
int vmm64_on_kernel_root(void){return active&&cr3()==kernel_vmm.physical;}
int vmm64_user_root_sync(uint64_t root)
{
    if(!active||(flags64()&512)||!pmm64_is_allocated(pmm64_boot_state(),root)||kernel_vmm.pool[1])return 0;
    for(unsigned i=0;i<512;i++)if(kernel_vmm.pool[i]&4)return 0;
    uint64_t *dst=(void *)(uintptr_t)root;
    for(unsigned i=0;i<512;i++)if(i!=1)dst[i]=kernel_vmm.pool[i];
    return 1;
}
void vmm64_select_root(uint64_t root)
{
    if(!active||(flags64()&512))halt64();
    if(root){if(!vmm64_user_root_sync(root))halt64();}
    else root=kernel_vmm.physical;
    if(cr3()!=root)__asm__ volatile("mov %0,%%cr3"::"r"(root):"memory");
}
