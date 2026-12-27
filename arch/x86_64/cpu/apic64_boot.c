#include "apic64.h"
#include "serial64.h"
#include "vmm64.h"

static struct apic64_bus bus;
static int ready;
static volatile unsigned armed,delivered,spurious;
static uint64_t flags(void){uint64_t x;__asm__ volatile("pushfq; popq %0":"=r"(x)::"memory");return x;}
static uint64_t msr_read(uint32_t r){uint32_t lo,hi;__asm__ volatile("rdmsr":"=a"(lo),"=d"(hi):"c"(r));return ((uint64_t)hi<<32)|lo;}
static void msr_write(uint32_t r,uint64_t v){__asm__ volatile("wrmsr"::"c"(r),"a"((uint32_t)v),"d"((uint32_t)(v>>32)):"memory");}
static __attribute__((used,noinline)) uint32_t lapic_read(void *ctx,unsigned reg)
{
    (void)ctx;
    if(bus.x2)return (uint32_t)msr_read(0x800u+reg/16);
    return *(volatile uint32_t *)(uintptr_t)(VMM64_LAPIC_VA+reg);
}
static __attribute__((used,noinline)) void lapic_write(void *ctx,unsigned reg,uint32_t value)
{
    (void)ctx;
    if(bus.x2)msr_write(0x800u+reg/16,value);
    else *(volatile uint32_t *)(uintptr_t)(VMM64_LAPIC_VA+reg)=value;
}
static void field(const char *name,uint64_t n){serial64_write(name);serial64_write("0x");serial64_hex(n);serial64_write("\n");}
int apic64_initialize(void)
{
    uint32_t a,b,c,d;
    if(ready||(flags()&512))return 0;
    __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"0"(1u),"2"(0u));
    (void)a;(void)b;
    if(!(d&(1u<<9))||!(d&(1u<<5)))return 0;
    uint64_t base=msr_read(0x1b);
    if(!(base&(1u<<8)))return 0; /* BSP */
    bus.x2=!!(base&(1u<<10));
    if(bus.x2&&(!(c&(1u<<21))||!(base&(1u<<11))))return 0;
    if(!bus.x2){
        uint64_t physical=base&UINT64_C(0x000ffffffffff000);
        if(!vmm64_map_lapic(physical))return 0;
        if(!(base&(1u<<11)))msr_write(0x1b,base|(1u<<11));
        if(!(msr_read(0x1b)&(1u<<11)))return 0;
    }
    __asm__ volatile("leaq lapic_read(%%rip),%0; leaq lapic_write(%%rip),%1":"=r"(bus.read),"=r"(bus.write));
    bus.ctx=0;
    io64_out(0x21,0xff);io64_out(0xa1,0xff);
    if(io64_in(0x21)!=0xff||io64_in(0xa1)!=0xff)return 0;
    serial64_write("SNAROS P23 LEGACY PIC MASKED\n");
    if(!apic64_configure(&bus))return 0;
    uint32_t id=lapic_read(0,APIC64_ID);
    field("SNAROS P23 APIC MODE ",bus.x2?2:1);
    field("SNAROS P23 APIC ID ",bus.x2?id:id>>24);
    field("SNAROS P23 APIC VERSION ",lapic_read(0,APIC64_VERSION));
    ready=1;
    serial64_write("SNAROS P23 LOCAL APIC CONFIG OK\n");return 1;
}
int apic64_handle_irq(const struct cpu64_frame *f)
{
    if(!ready||f->error)return 0;
    if(f->vector==APIC64_SPURIOUS_VECTOR){
        if(apic64_in_service(&bus,APIC64_SPURIOUS_VECTOR))return 0;
        spurious++;return 1; /* architecturally no EOI for spurious interrupt */
    }
    if(f->vector!=APIC64_SELF_VECTOR||!armed||!(f->rflags&512)||
       !apic64_acknowledge(&bus,APIC64_SELF_VECTOR))return 0;
    armed=0;delivered++;return 1;
}
int apic64_self_test(void)
{
    if(!ready||(flags()&512)||delivered||spurious||armed)return 0;
    /* Software INT checks the spurious dispatch policy; it is not claimed
       to be an actual spurious APIC event. */
    __asm__ volatile("int $0xff":::"memory");
    if(spurious!=1)return 0;
    serial64_write("SNAROS P23 SPURIOUS NO EOI OK\n");
    for(unsigned trial=1;trial<=2;trial++){
        armed=1;
        if(!apic64_send_self(&bus))return 0;
        /* Bounded interrupt-enabled polling; no unbounded HLT and
           no requirement for a working timer. */
        __asm__ volatile("sti":::"memory");
        for(unsigned i=0;i<1000000&&armed;i++)
            __asm__ volatile("pause":::"memory");
        __asm__ volatile("cli":::"memory");
        if(armed||delivered!=trial||apic64_in_service(&bus,APIC64_SELF_VECTOR)||(flags()&512))return 0;
    }
    field("SNAROS P23 SELF IPI COUNT ",delivered);
    serial64_write("SNAROS P23 REAL IRQ EOI OK\n");return 1;
}

uint32_t apic64_id(void){uint32_t id=lapic_read(0,APIC64_ID);return bus.x2?id:id>>24;}
uint64_t apic64_physical(void){return msr_read(0x1b)&UINT64_C(0x000ffffffffff000);}
void apic64_calibration_start(void){lapic_write(0,0x320,APIC64_MASK|0x40);lapic_write(0,0x3e0,3);lapic_write(0,0x380,UINT32_MAX);}
uint32_t apic64_timer_current(void){return lapic_read(0,0x390);}
void apic64_timer_stop(void){lapic_write(0,0x320,APIC64_MASK|0x40);lapic_write(0,0x380,0);}
void apic64_timer_periodic(uint32_t count){lapic_write(0,0x3e0,3);lapic_write(0,0x320,(1u<<17)|0x40);lapic_write(0,0x380,count);}
void apic64_allow_irqs(void){lapic_write(0,APIC64_TPR,0);}
int apic64_external_eoi(unsigned vector){
    if(!ready||(vector!=0x31&&vector!=0x40)||!apic64_in_service(&bus,vector))return 0;
    lapic_write(0,APIC64_EOI,0);return !apic64_in_service(&bus,vector);
}
