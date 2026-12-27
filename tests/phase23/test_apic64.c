#include "apic64.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct model {uint32_t regs[64];unsigned eoi,ipi,writes;int stuck,ignore_mask;};
static uint32_t read_reg(void *ctx,unsigned off)
{
    struct model *m=ctx;assert(off%16==0&&off<1024);
    if(off==APIC64_ICR&&m->stuck)return 1u<<12;
    return m->regs[off/16];
}
static void write_reg(void *ctx,unsigned off,uint32_t val)
{
    struct model *m=ctx;assert(off%16==0&&off<1024);m->writes++;
    if(off==APIC64_EOI){
        assert(val==0);m->eoi++;
        /* Hardware clears highest in-service vector. */
        for(int i=7;i>=0;i--)if(m->regs[APIC64_ISR/16+i]){
            uint32_t x=m->regs[APIC64_ISR/16+i];m->regs[APIC64_ISR/16+i]&=~(1u<<(31-__builtin_clz(x)));break;
        }
        return;
    }
    if(off==APIC64_ICR||off==APIC64_SELF_IPI){
        assert(val==(off==APIC64_ICR?((1u<<18)|APIC64_SELF_VECTOR):APIC64_SELF_VECTOR));
        m->ipi++;m->regs[(APIC64_ISR+16*(APIC64_SELF_VECTOR/32))/16]|=1u<<(APIC64_SELF_VECTOR%32);
    }
    m->regs[off/16]=m->ignore_mask?val&~APIC64_MASK:val;
}
int main(void)
{
    struct model m;struct apic64_bus b={read_reg,write_reg,&m,0};
    for(unsigned mode=0;mode<=1;mode++)for(unsigned max=3;max<=6;max++){
        memset(&m,0,sizeof m);b.x2=mode;
        m.regs[APIC64_VERSION/16]=(max<<16)|0x14;
        assert(apic64_configure(&b));
        assert((m.regs[APIC64_SVR/16]&0x1ff)==0x1ff&&m.regs[APIC64_TPR/16]==0xd0);
        unsigned lvt[]={0x320,0x350,0x360,0x370,0x340,0x330,0x2f0};
        for(unsigned i=0;i<=max;i++)assert(m.regs[lvt[i]/16]&APIC64_MASK);
        assert(!apic64_acknowledge(&b,255)&&!apic64_acknowledge(&b,APIC64_SELF_VECTOR)&&!m.eoi);
        for(unsigned i=1;i<=2;i++){
            assert(apic64_send_self(&b)&&m.ipi==i&&apic64_in_service(&b,APIC64_SELF_VECTOR));
            m.regs[(APIC64_ISR+7*16)/16]|=1u<<31;
            assert(!apic64_acknowledge(&b,APIC64_SELF_VECTOR)&&m.eoi==i-1);
            m.regs[(APIC64_ISR+7*16)/16]&=~(1u<<31);
            assert(apic64_acknowledge(&b,APIC64_SELF_VECTOR)&&m.eoi==i&&!apic64_in_service(&b,APIC64_SELF_VECTOR));
        }
    }
    memset(&m,0,sizeof m);b.x2=0;m.regs[APIC64_VERSION/16]=0x50014;
    m.stuck=1;assert(!apic64_send_self(&b)&&!m.ipi);
    m.stuck=0;m.regs[APIC64_ISR/16]=1;assert(!apic64_configure(&b)&&!m.writes);
    m.regs[APIC64_ISR/16]=0;m.ignore_mask=1;assert(!apic64_configure(&b));
    puts("PASS: mocked xAPIC/x2APIC LVT masks, spurious policy, IPI encoding, bounded busy, in-service/EOI ordering and rejection paths");
}
