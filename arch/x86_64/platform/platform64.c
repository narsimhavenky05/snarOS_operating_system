#include "platform64.h"
#include "vmm64.h"
#include "apic64.h"
#include "serial64.h"
static struct acpi64 acpi;
static unsigned redirs[IO64_MAX];
static volatile uint64_t ticks;
static unsigned interval;
static __attribute__((used)) const uint8_t *firmware_read(void *ctx,uint64_t pa,size_t n)
{
    const struct boot64 *b=ctx;
    if(!pa||pa>=UINT64_C(0x800000000000)||n>UINT64_C(0x800000000000)-pa)return 0;
    /* Only read firmware RAM, not MMIO, and only within a single descriptor. */
    for(uint64_t i=0;i<b->map_size;i+=b->descriptor_size){
        const struct boot64_descriptor *d=(const void *)(uintptr_t)(b->map_base+i);
        if(d->type!=9&&d->type!=10&&d->type!=4&&d->type!=6)continue;
        if(d->pages>UINT64_MAX/4096)continue;
        uint64_t bytes=d->pages*4096;
        if(pa>=d->physical_start&&pa-d->physical_start<=bytes&&n<=bytes-(pa-d->physical_start))
            return (const void *)(uintptr_t)pa;
    }
    return 0;
}
int platform64_discover(const struct boot64 *b){acpi64_read_fn read;__asm__ volatile("leaq firmware_read(%%rip),%0":"=r"(read));
    return acpi64_parse(read,(void *)b,b->rsdp,&acpi);}
static uint32_t io_read(unsigned i,unsigned r)
{
    volatile uint32_t *p=(void *)(uintptr_t)(VMM64_IOAPIC_VA+i*4096);
    p[0]=r;return p[4];
}
static void io_write(unsigned i,unsigned r,uint32_t v)
{
    volatile uint32_t *p=(void *)(uintptr_t)(VMM64_IOAPIC_VA+i*4096);
    p[0]=r;p[4]=v;
}
int platform64_init(void)
{
    if(apic64_physical()!=acpi.lapic||apic64_id()>255||acpi.hpet==acpi.lapic)return 0;
    for(unsigned i=0;i<acpi.io_count;i++){
        if(acpi.io[i].base==acpi.hpet||acpi.io[i].base==acpi.lapic)return 0;
        if(!vmm64_map_mmio(VMM64_IOAPIC_VA+i*4096,acpi.io[i].base))return 0;
        uint32_t ver=io_read(i,1);unsigned count=((ver>>16)&255)+1;
        if((ver&255)==255||(ver&255)<0x10||count>120||acpi.io[i].gsi>UINT32_MAX-count||
           (io_read(i,0)>>24&15)!=acpi.io[i].id)return 0;
        redirs[i]=count;
        for(unsigned j=0;j<i;j++)if(acpi.io[i].gsi<acpi.io[j].gsi+redirs[j]&&acpi.io[j].gsi<acpi.io[i].gsi+count)return 0;
        for(unsigned j=0;j<count;j++){unsigned reg=0x10+2*j;io_write(i,reg,(1u<<16)|0x40);if(!(io_read(i,reg)&(1u<<16)))return 0;}
    }
    serial64_write("SNAROS P24 ACPI MADT IOAPIC OK\n");return 1;
}
int platform64_route_keyboard(void)
{
    uint32_t gsi=acpi.isa_gsi[1],low=io64_route_word(IRQ64_KEYBOARD,acpi.isa_flags[1]),high=apic64_id()<<24;
    for(unsigned i=0;i<acpi.io_count;i++)if(gsi>=acpi.io[i].gsi&&gsi-acpi.io[i].gsi<redirs[i]){
        unsigned reg=0x10+2*(gsi-acpi.io[i].gsi);
        io_write(i,reg,low|(1u<<16));io_write(i,reg+1,high);io_write(i,reg,low);
        if((io_read(i,reg)&0x1afff)!=low||(io_read(i,reg+1)&0xff000000)!=high)return 0;
        serial64_write("SNAROS P24 ISA IRQ1 ROUTE OK\n");return 1;
    }
    return 0;
}
static volatile uint64_t *hpet(unsigned r){return (void *)(uintptr_t)(VMM64_HPET_VA+r);}
int timer64_prepare(void)
{
    if(!vmm64_map_mmio(VMM64_HPET_VA,acpi.hpet))return 0;
    uint64_t cap=*hpet(0),period=cap>>32;
    if(!(cap&(1u<<13))||!period||period>100000000)return 0;
    *hpet(0x10)=0;*hpet(0xf0)=0;*hpet(0x10)=1;
    uint64_t start=*hpet(0xf0),target=(UINT64_C(10000000000000)+period-1)/period;
    apic64_calibration_start();
    unsigned i;for(i=0;i<10000000;i++){if(*hpet(0xf0)-start>=target)break;__asm__ volatile("pause");}
    uint32_t elapsed=UINT32_MAX-apic64_timer_current();apic64_timer_stop();
    if(i==10000000||elapsed<100||elapsed>UINT32_MAX/2)return 0;
    interval=elapsed;serial64_write("SNAROS P25 HPET CALIBRATION OK\n");return 1;
}
void timer64_start(void){apic64_timer_periodic(interval);apic64_allow_irqs();}
void timer64_irq(void){ticks++;}
uint64_t timer64_ticks(void){return ticks;}
