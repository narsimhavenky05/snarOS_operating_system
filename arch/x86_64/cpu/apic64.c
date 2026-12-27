#include "apic64.h"
static int valid(const struct apic64_bus *b){return b&&b->read&&b->write;}
static uint32_t rd(const struct apic64_bus *b,unsigned r){return b->read(b->ctx,r);}
static void wr(const struct apic64_bus *b,unsigned r,uint32_t n){b->write(b->ctx,r,n);}
int apic64_in_service(const struct apic64_bus *b,unsigned vector)
{
    return valid(b)&&vector<256&&!!(rd(b,APIC64_ISR+16*(vector/32))&(1u<<(vector%32)));
}
int apic64_configure(const struct apic64_bus *b)
{
    if(!valid(b))return 0;
    uint32_t v=rd(b,APIC64_VERSION);unsigned max=(v>>16)&255;
    if((v&255)<0x10||(v&255)==255||max<3||max>6)return 0;
    /* Fail closed on firmware-owned pending in-service interrupts. */
    for(unsigned i=0;i<8;i++)if(rd(b,APIC64_ISR+i*16))return 0;
    static const unsigned lvt[]={0x320,0x350,0x360,0x370,0x340,0x330,0x2f0};
    unsigned n=max+1;
    wr(b,APIC64_TPR,0xd0); /* only higher-priority classes during test */
    for(unsigned i=0;i<n;i++){
        wr(b,lvt[i],APIC64_MASK|0x40);
        if(!(rd(b,lvt[i])&APIC64_MASK))return 0;
    }
    wr(b,APIC64_INITIAL_COUNT,0);
    wr(b,APIC64_SVR,0x100|APIC64_SPURIOUS_VECTOR);
    return (rd(b,APIC64_SVR)&0x1ff)==(0x100|APIC64_SPURIOUS_VECTOR)&&
           (rd(b,APIC64_TPR)&255)==0xd0;
}
static int wait_icr(const struct apic64_bus *b)
{
    for(unsigned i=0;i<100000;i++)if(!(rd(b,APIC64_ICR)&(1u<<12)))return 1;
    return 0;
}
int apic64_send_self(const struct apic64_bus *b)
{
    if(!valid(b))return 0;
    if(b->x2){wr(b,APIC64_SELF_IPI,APIC64_SELF_VECTOR);return 1;}
    if(!wait_icr(b))return 0;
    wr(b,APIC64_ICR,(1u<<18)|APIC64_SELF_VECTOR); /* fixed, self shorthand */
    return wait_icr(b);
}
int apic64_acknowledge(const struct apic64_bus *b,unsigned vector)
{
    /* Only acknowledge the real in-service vector, never a spurious vector. */
    if(vector!=APIC64_SELF_VECTOR||!apic64_in_service(b,vector))return 0;
    for(unsigned i=vector+1;i<256;i++)if(apic64_in_service(b,i))return 0;
    wr(b,APIC64_EOI,0);
    return !apic64_in_service(b,vector);
}
