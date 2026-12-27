#include "cpu64.h"

struct cpu64_tss_descriptor cpu64_encode_tss(uint64_t base)
{
    uint64_t limit=sizeof(struct cpu64_tss)-1;
    struct cpu64_tss_descriptor d;
    d.low=(limit&0xffffu)|((base&0xffffffu)<<16)|
          (UINT64_C(0x89)<<40)|((limit&0xf0000u)<<32)|
          (((base>>24)&0xffu)<<56);
    d.high=base>>32;
    return d;
}
struct cpu64_gate cpu64_encode_gate(uint64_t handler,unsigned ist)
{
    struct cpu64_gate g={
        .offset_low=(uint16_t)handler,.selector=CPU64_CODE_SELECTOR,
        .ist=(uint8_t)(ist&7u),.attributes=0x8e,
        .offset_mid=(uint16_t)(handler>>16),.offset_high=(uint32_t)(handler>>32),
        .reserved=0
    };
    return g;
}
uint64_t cpu64_gate_address(const struct cpu64_gate *g)
{
    return (uint64_t)g->offset_low|((uint64_t)g->offset_mid<<16)|
           ((uint64_t)g->offset_high<<32);
}
unsigned cpu64_vector_ist(unsigned vector)
{
    switch(vector){
        case 8:return 1;  /* Double fault. */
        case 2:return 2;  /* NMI. */
        case 18:return 3; /* Machine check. */
        case CPU64_IST_TEST_VECTOR:return 4;
        default:return 0;
    }
}
int cpu64_range_contains(uint64_t start,uint64_t end,uint64_t at,uint64_t bytes)
{
    return start<=end && at>=start && at<=end && bytes<=end-at;
}
int cpu64_address_canonical48(uint64_t a)
{
    uint64_t high=a>>48;
    return ((a>>47)&1u)?high==0xffffu:high==0;
}
