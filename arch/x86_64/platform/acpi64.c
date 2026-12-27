#include "platform64.h"
static uint16_t u16(const uint8_t *p){return (uint16_t)p[0]|(uint16_t)p[1]<<8;}
static uint32_t u32(const uint8_t *p){return (uint32_t)u16(p)|(uint32_t)u16(p+2)<<16;}
static uint64_t u64(const uint8_t *p){return (uint64_t)u32(p)|(uint64_t)u32(p+4)<<32;}
static int eq(const uint8_t *p,const char *s,unsigned n){while(n--)if(*p++!=(uint8_t)*s++)return 0;return 1;}
static int sum(const uint8_t *p,size_t n){uint8_t x=0;while(n--)x+=*p++;return !x;}
static const uint8_t *table(acpi64_read_fn read,void *ctx,uint64_t pa,size_t *n)
{
    const uint8_t *p=read(ctx,pa,36);
    if(!p)return 0;
    *n=u32(p+4);
    if(*n<36||*n>1024*1024)return 0;
    p=read(ctx,pa,*n);return p&&sum(p,*n)?p:0;
}
static int madt(const uint8_t *p,size_t n,struct acpi64 *a)
{
    if(n<44)return 0;
    a->lapic=u32(p+36);
    unsigned iso=0,override=0;
    for(size_t i=44;i<n;){
        if(n-i<2||p[i+1]<2||p[i+1]>n-i)return 0;
        const uint8_t *r=p+i;unsigned len=r[1];
        switch(r[0]){
        case 0: if(len<8)return 0;if(u32(r+4)&1)a->cpus++;break;
        case 9: if(len<16)return 0;if(u32(r+8)&1)a->cpus++;break;
        case 1:
            if(len<12||a->io_count>=IO64_MAX||!u32(r+4)||(u32(r+4)&4095))return 0;
            for(unsigned j=0;j<a->io_count;j++)if(a->io[j].base==u32(r+4)||a->io[j].id==r[2]||a->io[j].gsi==u32(r+8))return 0;
            a->io[a->io_count++]=(struct io64_info){u32(r+4),u32(r+8),r[2]};break;
        case 2:{
            if(len<10||r[2]||r[3]>=16||(iso&(1u<<r[3])))return 0;
            uint16_t f=u16(r+8);if(f>15||(f&3)==2||((f>>2)&3)==2)return 0;
            iso|=1u<<r[3];a->isa_gsi[r[3]]=u32(r+4);a->isa_flags[r[3]]=f;break;}
        case 5: if(len<12||override++)return 0;a->lapic=u64(r+4);break;
        default:break;
        }
        i+=len;
    }
    return a->lapic&&!(a->lapic&4095)&&a->cpus&&a->io_count;
}
int acpi64_parse(acpi64_read_fn read,void *ctx,uint64_t rsdp,struct acpi64 *a)
{
    if(!read||!rsdp||!a)return 0;
    *a=(struct acpi64){0};for(unsigned i=0;i<16;i++)a->isa_gsi[i]=i;
    const uint8_t *r=read(ctx,rsdp,36);
    if(!r||!eq(r,"RSD PTR ",8)||r[15]<2||!sum(r,20))return 0;
    size_t n=u32(r+20);
    if(n<36||n>4096)return 0;
    r=read(ctx,rsdp,n);
    if(!r||!sum(r,n))return 0;
    const uint8_t *xs=table(read,ctx,u64(r+24),&n);
    if(!xs||!eq(xs,"XSDT",4)||(n-36)%8)return 0;
    int found=0,hpet=0;
    for(size_t i=36;i<n;i+=8){
        uint64_t pa=u64(xs+i);const uint8_t *p=read(ctx,pa,36);size_t len;
        if(!p)return 0;
        if(eq(p,"APIC",4)){
            p=table(read,ctx,pa,&len);if(found++||!p||!madt(p,len,a))return 0;
        }else if(eq(p,"HPET",4)){
            p=table(read,ctx,pa,&len);
            if(hpet++||!p||len<56||p[40]!=0||p[42]!=0)return 0;
            a->hpet=u64(p+44);if(!a->hpet||(a->hpet&4095))return 0;
        }
    }
    return found==1&&hpet==1;
}
uint32_t io64_route_word(unsigned vector,unsigned flags)
{
    if(vector<32||vector>=255||flags>15||(flags&3)==2||((flags>>2)&3)==2)return UINT32_MAX;
    return vector|((flags&3)==3?1u<<13:0)|(((flags>>2)&3)==3?1u<<15:0);
}
