#include "storage64.h"
static uint32_t config_address(struct pci64_addr a,unsigned off)
{
    return UINT32_C(0x80000000)|((uint32_t)a.bus<<16)|((uint32_t)a.device<<11)|
        ((uint32_t)a.function<<8)|(off&0xfcu);
}
uint32_t pci64_config_read(void *unused,struct pci64_addr a,unsigned off)
{
    (void)unused;if(a.device>=32||a.function>=8||off>=256)return UINT32_MAX;
    uint32_t value,addr=config_address(a,off);
    __asm__ volatile("outl %0,%1"::"a"(addr),"Nd"((uint16_t)0xcf8):"memory");
    __asm__ volatile("inl %1,%0":"=a"(value):"Nd"((uint16_t)0xcfc):"memory");
    return value;
}
int pci64_scan(pci64_read_fn read,void *ctx,pci64_visit_fn visit,void *arg,unsigned *count)
{
    if(!read||!count)return 0;
    unsigned seen=0;
    for(unsigned bus=0;bus<256;bus++)for(unsigned dev=0;dev<32;dev++){
        struct pci64_addr a={(uint8_t)bus,(uint8_t)dev,0};
        uint32_t id=read(ctx,a,0);
        if((id&0xffff)==0xffff)continue;
        unsigned funcs=(read(ctx,a,12)&(UINT32_C(1)<<23))?8:1;
        for(unsigned fn=0;fn<funcs;fn++){
            a.function=(uint8_t)fn;id=read(ctx,a,0);
            if((id&0xffff)==0xffff)continue;
            uint32_t c=read(ctx,a,8),h=read(ctx,a,12);
            struct pci64_device d={a,(uint16_t)id,(uint16_t)(id>>16),
                (uint8_t)(c>>24),(uint8_t)(c>>16),(uint8_t)(c>>8),(uint8_t)(h>>16)};
            seen++;
            if(visit&&!visit(arg,&d))return 0;
        }
    }
    *count=seen;return 1;
}
static int bar_address(pci64_read_fn read,void *ctx,struct pci64_addr a,unsigned target,uint64_t *base)
{
    if(target>=6)return 0;
    for(unsigned bar=0;bar<6;bar++){
        uint32_t lo=read(ctx,a,16+bar*4);
        unsigned type=(lo>>1)&3;
        if(lo&1){if(bar==target)return 0;continue;}
        if(type==2){
            if(bar==5||target==bar+1)return 0;
            if(bar==target){
                *base=((uint64_t)read(ctx,a,16+(bar+1)*4)<<32)|(lo&~UINT32_C(15));
                return *base!=0;
            }
            bar++;continue;
        }
        if(bar==target){
            if(type||!(lo&~UINT32_C(15)))return 0;
            *base=lo&~UINT32_C(15);return 1;
        }
    }
    return 0;
}
int pci64_virtio_caps(pci64_read_fn read,void *ctx,struct pci64_addr a,struct pci64_cap caps[5])
{
    if(!read||!caps||(read(ctx,a,0)!=UINT32_C(0x10421af4))||
       ((read(ctx,a,12)>>16)&0x7f)!=0||!(read(ctx,a,4)&(1u<<20)))return 0;
    struct pci64_cap out[5]={{0}};
    unsigned off=read(ctx,a,0x34)&255;uint64_t visited=0;
    while(off){
        if(off<0x40||off>0xfc||(off&3))return 0;
        unsigned slot=off/4;
        if(visited&(UINT64_C(1)<<slot))return 0;
        visited|=UINT64_C(1)<<slot;
        uint32_t head=read(ctx,a,off);
        unsigned next=(head>>8)&255,len=(head>>16)&255,type=head>>24;
        if((head&255)==9&&type>=1&&type<=4){
            if(len<16||off+len>256||out[type].length||(type==2&&len<20))return 0;
            unsigned bar=read(ctx,a,off+4)&255;uint64_t base;
            uint32_t offset=read(ctx,a,off+8),length=read(ctx,a,off+12);
            if(!bar_address(read,ctx,a,bar,&base)||!length||offset>0x100000||
               length>0x100000||base>UINT64_MAX-offset||base+offset>UINT64_MAX-length)return 0;
            out[type]=(struct pci64_cap){base+offset,length,type==2?read(ctx,a,off+16):0};
        }
        off=next;
    }
    if(out[1].length<56||out[2].length<2||out[4].length<8)return 0;
    /* Only the common, notify, and device configuration are required.
       The ISR status capability may be present but is not used in polling. */
    for(unsigned i=0;i<5;i++)caps[i]=out[i];
    return 1;
}
int pci64_enable_memory_master(struct pci64_addr a,int enable)
{
    uint16_t command=(uint16_t)pci64_config_read(0,a,4);
    command=(uint16_t)((command|0x402u)&~4u);
    if(enable)command|=4;
    uint32_t addr=config_address(a,4);
    __asm__ volatile("outl %0,%1"::"a"(addr),"Nd"((uint16_t)0xcf8):"memory");
    __asm__ volatile("outw %0,%1"::"a"(command),"Nd"((uint16_t)0xcfc):"memory");
    return ((uint16_t)pci64_config_read(0,a,4)&0x406u)==(command&0x406u);
}
