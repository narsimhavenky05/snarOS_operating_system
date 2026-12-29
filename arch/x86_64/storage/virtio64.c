#include "storage64.h"
#include "platform64.h"
#include "vmm64.h"
#include "pmm64.h"
#include "serial64.h"
#include "virtqueue64.h"
#define SPINS 10000000u
struct virtio64 {
    struct pci64_addr addr;
    volatile uint8_t *common,*notify,*config,*dma;
    uint64_t physical,sectors;
    unsigned ready,busy,writable;
    uint16_t sequence;
};
static struct virtio64 dev;
static uint64_t mmio_pages[VMM64_STORAGE_PAGES];
static unsigned mmio_count;
static volatile uint8_t *map_registers(uint64_t pa,unsigned n)
{
    if(!n||pa>UINT64_MAX-n||((pa&4095)+n)>4096)return 0; /* known QEMU registers only */
    uint64_t page=pa&~UINT64_C(4095);unsigned i;
    for(i=0;i<mmio_count;i++)if(mmio_pages[i]==page)break;
    if(i==mmio_count){
        if(i==VMM64_STORAGE_PAGES||!vmm64_map_mmio(VMM64_STORAGE_VA+(uint64_t)i*4096,page))return 0;
        mmio_pages[mmio_count++]=page;
    }
    return (void *)(uintptr_t)(VMM64_STORAGE_VA+(uint64_t)i*4096+(pa&4095));
}
static int stop(struct virtio64 *v)
{
    v->ready=0;
    if(v->common){v->common[20]=0;vq64_barrier();}
    /* Never free/reuse DMA backing on failure; disable bus mastering. */
    (void)pci64_enable_memory_master(v->addr,0);
    return 0;
}
static int request(void *ctx,uint64_t sector,unsigned op,const void *src,void *dst)
{
    struct virtio64 *v=ctx;
    if(!v||!v->ready||v->busy||(op!=VQ64_FLUSH&&sector>=v->sectors)||(op!=VQ64_IN&&!v->writable)||(op==VQ64_IN&&!dst)||!vmm64_on_kernel_root())return 0;
    v->busy=1;
    uint16_t prev=v->sequence;
    if(!vq64_submit_op(v->dma,v->physical,prev,sector,op,src)){v->busy=0;return stop(v);}
    vq64_w16(v->notify,0,0);
    int result=0;
    for(unsigned i=0;i<SPINS;i++){
        result=vq64_finish_op(v->dma,prev,op,dst);
        if(result)break;
        __asm__ volatile("pause":::"memory");
    }
    if(result!=1){
        serial64_write("SNAROS P42 BLOCK FAILURE lba=0x");serial64_hex(sector);
        serial64_write(" used=0x");serial64_hex(vq64_r16(v->dma,VQ_USED+2));
        serial64_write(" expected=0x");serial64_hex((uint16_t)(prev+1));
        serial64_write(" status=0x");serial64_hex(v->dma[VQ_STATUS]);serial64_write("\n");
        v->busy=0;return stop(v);
    }
    v->sequence=(uint16_t)(prev+1);v->busy=0;return 1;
}
static __attribute__((used)) int read_sector(void *c,uint64_t s,void *p){return request(c,s,VQ64_IN,0,p);}
static __attribute__((used)) int write_sector(void *c,uint64_t s,const void *p){return request(c,s,VQ64_OUT,p,0);}
static __attribute__((used)) int flush_disk(void *c){return request(c,0,VQ64_FLUSH,0,0);}
int virtio64_init(const struct pci64_device *d,struct block64 *out)
{
    if(!d||!out||dev.physical||dev.common||!vmm64_on_kernel_root())return 0;
    struct pci64_cap caps[5];uint64_t flags=irq64_save();unsigned stage=1;
    dev.addr=d->addr;
    pci64_read_fn read;__asm__ volatile("leaq pci64_config_read(%%rip),%0":"=r"(read));
    if(!pci64_virtio_caps(read,0,d->addr,caps)||
        !pci64_enable_memory_master(d->addr,0))goto fail;
    stage=2;
    if((caps[1].physical&3)||(caps[4].physical&3))goto fail;
    dev.common=map_registers(caps[1].physical,56);
    dev.config=map_registers(caps[4].physical,8);
    if(!dev.common||!dev.config)goto fail;
    volatile uint8_t *c=dev.common;
    c[20]=0;vq64_barrier();
    unsigned i;for(i=0;i<SPINS&&c[20];i++)__asm__ volatile("pause");
    if(c[20])goto fail;
    stage=3;
    c[20]=3; /* ACKNOWLEDGE | DRIVER */
    vq64_w32(c,0,0);uint32_t lo=vq64_r32(c,4);
    vq64_w32(c,0,1);uint32_t hi=vq64_r32(c,4);
    if(!(hi&1))goto fail;
    dev.writable=!(lo&(1u<<5))&&!!(lo&(1u<<9)); /* require FLUSH for writes */
    vq64_w32(c,8,0);vq64_w32(c,12,lo&((1u<<5)|(1u<<9)));
    vq64_w32(c,8,1);vq64_w32(c,12,1);
    c[20]=11;vq64_barrier();
    if(!(c[20]&8)||!vq64_r16(c,18))goto fail;
    stage=4;
    vq64_w16(c,16,0xffff);vq64_w16(c,22,0);
    if(vq64_r16(c,24)<VQ_N||vq64_r16(c,28))goto fail;
    vq64_w16(c,24,VQ_N);vq64_w16(c,26,0xffff);
    uint64_t notify_off=(uint64_t)vq64_r16(c,30)*caps[2].notify_multiplier;
    if(notify_off>caps[2].length-2||caps[2].physical>UINT64_MAX-notify_off||
       ((caps[2].physical+notify_off)&1))goto fail;
    stage=5;
    dev.notify=map_registers(caps[2].physical+notify_off,2);
    if(!dev.notify||!pmm64_alloc(pmm64_boot_state(),1,1,UINT64_C(0x100000000),&dev.physical))goto fail;
    dev.dma=(void *)(uintptr_t)dev.physical;
    for(i=0;i<4096;i++)dev.dma[i]=0;
    vq64_w16(dev.dma,VQ_AVAIL,1); /* NO_INTERRUPT */
    vq64_w64(c,32,dev.physical);vq64_w64(c,40,dev.physical+VQ_AVAIL);vq64_w64(c,48,dev.physical+VQ_USED);
    vq64_barrier();vq64_w16(c,28,1);
    if(vq64_r16(c,28)!=1)goto fail;
    stage=6;
    if(!pci64_enable_memory_master(d->addr,1))goto fail;
    c[20]=15;vq64_barrier();
    if((c[20]&15)!=15||(c[20]&0xc0))goto fail;
    stage=7;
    for(i=0;i<32;i++){
        uint8_t generation=c[21];vq64_barrier();
        uint64_t sectors=(uint64_t)vq64_r32(dev.config,0)|((uint64_t)vq64_r32(dev.config,4)<<32);
        vq64_barrier();if(generation==c[21]){dev.sectors=sectors;break;}
    }
    if(!dev.sectors)goto fail;
    dev.ready=1;*out=(struct block64){.sectors=dev.sectors,.context=&dev};
    /* Form runtime pointer explicitly; the kernel ELF has no relocator. */
    block64_read_fn fn;__asm__ volatile("leaq read_sector(%%rip),%0":"=r"(fn));
    out->read=fn;
    if(dev.writable){
        block64_write_fn write;block64_flush_fn flush;
        __asm__ volatile("leaq write_sector(%%rip),%0; leaq flush_disk(%%rip),%1":"=r"(write),"=r"(flush));
        out->write=write;out->flush=flush;
    }
    irq64_restore(flags);return 1;
fail:
    serial64_write("SNAROS P38 INIT FAILURE stage=0x");serial64_hex(stage);serial64_write("\n");
    stop(&dev);irq64_restore(flags);return 0;
}
