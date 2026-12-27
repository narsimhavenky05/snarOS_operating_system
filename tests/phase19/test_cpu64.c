#include "cpu64.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    uint64_t addresses[]={0,0x123456789abcu,UINT64_C(0xffff8000fedcba98),
                          UINT64_C(0xffffffffffffffff)};
    const unsigned errors[]={8,10,11,12,13,14,17,21,29,30};
    for(unsigned a=0;a<sizeof addresses/sizeof addresses[0];a++){
        uint64_t base=addresses[a];
        struct cpu64_tss_descriptor d=cpu64_encode_tss(base);
        uint64_t reconstructed=((d.low>>16)&0xffffffu)|
            (((d.low>>56)&0xffu)<<24)|(d.high<<32);
        assert(reconstructed==base&&((d.low>>40)&0xff)==0x89&&
               (d.low&0xffff)==103&&((d.low>>48)&0xff)==0&&d.high==(base>>32));
        for(unsigned i=0;i<256;i++){
            unsigned ist=cpu64_vector_ist(i);
            unsigned expected=(i==8?1:i==2?2:i==18?3:i==0xf1?4:0);
            assert(ist==expected);
            struct cpu64_gate g=cpu64_encode_gate(base+i,ist);
            assert(cpu64_gate_address(&g)==base+i&&g.selector==8&&
                   g.ist==ist&&g.attributes==0x8e&&!g.reserved);
            unsigned error=0;
            for(unsigned j=0;j<sizeof errors/sizeof errors[0];j++)error|=i==errors[j];
            assert(CPU64_VECTOR_HAS_ERROR(i)==error);
        }
    }
    assert(cpu64_address_canonical48(0));
    assert(cpu64_address_canonical48(UINT64_C(0x00007fffffffffff)));
    assert(cpu64_address_canonical48(UINT64_C(0xffff800000000000)));
    assert(!cpu64_address_canonical48(UINT64_C(0x0000800000000000)));
    assert(!cpu64_address_canonical48(UINT64_C(0xffff7fffffffffff)));
    assert(cpu64_range_contains(100,200,100,100));
    assert(cpu64_range_contains(100,200,200,0));
    assert(!cpu64_range_contains(100,200,200,1));
    assert(!cpu64_range_contains(100,200,99,1));
    assert(!cpu64_range_contains(100,200,101,UINT64_MAX));
    assert(!cpu64_range_contains(200,100,150,0));
    assert(cpu64_range_contains(UINT64_MAX-10,UINT64_MAX,UINT64_MAX-2,2));
    puts("PASS: 64-bit TSS encoding, all IDT gates/error vectors, canonical addresses and bounds");
    puts("PHASE 19 HOST CPU TEST PASS");
}
