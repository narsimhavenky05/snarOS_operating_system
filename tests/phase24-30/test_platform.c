#include "platform64.h"
#include "console64.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned char ram[4096];
static const uint8_t *read_table(void *ctx,uint64_t addr,size_t n)
{(void)ctx;return addr<=sizeof ram&&n<=sizeof ram-addr?ram+addr:0;}
static void put(unsigned offset,uint64_t v,unsigned n){for(unsigned i=0;i<n;i++)ram[offset+i]=(uint8_t)(v>>(8*i));}
static void checksum(unsigned start,unsigned n,unsigned at)
{ram[start+at]=0;unsigned sum=0;for(unsigned i=0;i<n;i++)sum+=ram[start+i];ram[start+at]=(uint8_t)(0-sum);}
static void fixture(void)
{
    memset(ram,0,sizeof ram);
    memcpy(ram+64,"RSD PTR ",8);ram[64+15]=2;put(64+20,36,4);put(64+24,128,8);checksum(64,20,8);checksum(64,36,32);
    memcpy(ram+128,"XSDT",4);put(132,52,4);put(164,256,8);put(172,512,8);checksum(128,52,9);
    memcpy(ram+256,"APIC",4);put(260,74,4);put(292,0xfee00000,4);
    ram[300]=0;ram[301]=8;put(304,1,4);
    ram[308]=1;ram[309]=12;ram[310]=2;put(312,0xfec00000,4);put(316,0,4);
    ram[320]=2;ram[321]=10;ram[323]=1;put(324,9,4);put(328,15,2);checksum(256,74,9);
    memcpy(ram+512,"HPET",4);put(516,56,4);put(556,0xfed00000,8);checksum(512,56,9);
}
int main(void)
{
    struct acpi64 a;fixture();assert(acpi64_parse(read_table,0,64,&a));
    assert(a.cpus==1&&a.lapic==0xfee00000&&a.hpet==0xfed00000&&a.io_count==1);
    assert(a.io[0].base==0xfec00000&&a.isa_gsi[1]==9&&a.isa_flags[1]==15);
    assert(io64_route_word(0x31,15)==0xa031&&io64_route_word(0x31,0)==0x31);
    assert(io64_route_word(0x31,2)==UINT32_MAX&&io64_route_word(255,0)==UINT32_MAX);
    ram[64+8]++;assert(!acpi64_parse(read_table,0,64,&a));fixture();
    ram[321]=0;checksum(256,74,9);assert(!acpi64_parse(read_table,0,64,&a));fixture();
    put(328,2,2);checksum(256,74,9);assert(!acpi64_parse(read_table,0,64,&a));fixture();
    put(164,4090,8);checksum(128,52,9);assert(!acpi64_parse(read_table,0,64,&a));fixture();
    ram[552]=1;checksum(512,56,9);assert(!acpi64_parse(read_table,0,64,&a));
    struct key64 k={0};
    assert(key64_decode(&k,0x1e)=='a'&&!key64_decode(&k,0x9e));
    assert(!key64_decode(&k,0x2a)&&key64_decode(&k,0x02)=='!'&&key64_decode(&k,0x1e)=='A');
    assert(!key64_decode(&k,0x36)&&!key64_decode(&k,0xaa)&&key64_decode(&k,0x1e)=='A');
    assert(!key64_decode(&k,0xb6)&&key64_decode(&k,0x1e)=='a');
    assert(!key64_decode(&k,0x3a)&&!key64_decode(&k,0x3a)&&key64_decode(&k,0x1e)=='A');
    assert(!key64_decode(&k,0x2a)&&key64_decode(&k,0x1e)=='a');
    assert(!key64_decode(&k,0xaa)&&!key64_decode(&k,0xba));
    assert(key64_decode(&k,0x0e)=='\b'&&key64_decode(&k,0x1c)=='\n');
    assert(!key64_decode(&k,0xe0)&&key64_decode(&k,0x48)==KEY64_UP);
    assert(!key64_decode(&k,0xe0)&&key64_decode(&k,0x50)==KEY64_DOWN);
    assert(!key64_decode(&k,0xe0)&&!key64_decode(&k,0xd0));
    assert(!key64_decode(&k,0xe0)&&key64_decode(&k,0x35)=='/');
    assert(!key64_decode(&k,0x45)&&key64_decode(&k,0x4f)=='1'&&key64_decode(&k,0x4e)=='+');
    assert(!key64_decode(&k,0xc5)&&!key64_decode(&k,0x45)&&!key64_decode(&k,0x4f));
    puts("PASS: ACPI checksums, bounded tables, MADT/HPET, ISO flags, I/O APIC route encoding, keyboard decoding");
}
