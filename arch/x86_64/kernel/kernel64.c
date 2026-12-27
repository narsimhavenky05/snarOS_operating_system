#include "boot64_validate.h"
#include "serial64.h"
#include "cpu64.h"
#include "pmm64.h"
#include "vmm64.h"
#include "heap64.h"
#include "apic64.h"
#ifndef SNAROS_CPU_TEST
#define SNAROS_CPU_TEST 0
#endif
#if SNAROS_CPU_TEST < 0 || SNAROS_CPU_TEST > 4
#error Invalid CPU test variant
#endif
static volatile uint64_t bss_probe;
static volatile uint64_t data_probe=UINT64_C(0x64beef01);
static void fail(const char *s)
{
    serial64_write("SNAROS P18 FAIL KERNEL ");serial64_write(s);serial64_write("\n");halt64();
}
static int long_mode(void)
{
    uint64_t cr0,cr4;uint32_t lo,hi;
    __asm__ volatile("mov %%cr0,%0":"=r"(cr0));
    __asm__ volatile("mov %%cr4,%0":"=r"(cr4));
    __asm__ volatile("rdmsr":"=a"(lo),"=d"(hi):"c"(UINT32_C(0xc0000080)));
    (void)hi;
    return (cr0&UINT64_C(0x80000001))==UINT64_C(0x80000001)&&(cr4&(1u<<5))&&(lo&(1u<<10));
}
static uint32_t pixel(uint32_t format,unsigned r,unsigned g,unsigned bl)
{
    return format==BOOT64_RGBX?(r|(g<<8)|(bl<<16)):(bl|(g<<8)|(r<<16));
}
static void draw(const struct boot64 *b)
{
    volatile uint32_t *fb=(volatile uint32_t *)(uintptr_t)b->fb_base;
    for(uint32_t y=0;y<b->height;y++)
        for(uint32_t x=0;x<b->width;x++){
            uint32_t col=pixel(b->pixel_format,12,22,38);
            if(y>=b->height/3&&y<b->height/2&&x>=b->width/8&&x<b->width-b->width/8)
                col=pixel(b->pixel_format,20,180,118);
            fb[(uint64_t)y*b->stride+x]=col;
        }
}
void kernel64_main(const struct boot64 *b)
{
    serial64_write("SNAROS P18 KERNEL64 ENTRY\n");
    if(!long_mode())fail("LONG MODE");
    uint64_t rsp,flags;
    __asm__ volatile("mov %%rsp,%0; pushfq; pop %1":"=r"(rsp),"=r"(flags));
    if(!b||bss_probe!=0||data_probe!=UINT64_C(0x64beef01)||
       (flags&((1u<<9)|(1u<<10))))fail("CPU/SECTIONS");
    uint64_t pages=0;
    if(!boot64_validate(b,&pages))fail("BOOT MAP");
    if(rsp<b->stack_base||rsp-b->stack_base>=b->stack_size)fail("STACK");
    uint64_t ip=(uintptr_t)&kernel64_main;
    if(ip<b->kernel_base||ip-b->kernel_base>=b->kernel_size)fail("KERNEL RANGE");
    serial64_write("SNAROS P18 LONG MODE OK\nSNAROS P18 STACK AND SECTIONS OK\n");
    serial64_write("SNAROS P18 MEMORY MAP OK\nSNAROS P18 CONVENTIONAL PAGES 0x");serial64_hex(pages);serial64_write("\n");
    if(!cpu64_initialize(b))fail("P19 CPU TABLES");
    if(!cpu64_self_test())fail("P19 CPU SELF TEST");
#if SNAROS_CPU_TEST >= 1 && SNAROS_CPU_TEST <= 3
    cpu64_run_fatal_test(SNAROS_CPU_TEST);
#endif
    if(!pmm64_boot_init(b))fail("P20 PMM INIT");
    serial64_write("SNAROS P20 PMM MAP OK\n");
    if(!pmm64_boot_self_test())fail("P20 PMM SELF TEST");
    if(!vmm64_boot_init(b))fail("P21 VMM INIT");
    if(!vmm64_boot_self_test())fail("P21 VMM SELF TEST");
#if SNAROS_CPU_TEST == 4
    vmm64_run_fatal_test();
#endif
    if(!heap64_boot_init()||!heap64_boot_self_test())fail("P22 HEAP");
    if(!apic64_initialize()||!apic64_self_test())fail("P23 LOCAL APIC");
    if(b->flags&BOOT64_FRAMEBUFFER){
        draw(b);serial64_write("SNAROS P18 GOP OK\n");
    }else serial64_write("SNAROS P18 GOP UNAVAILABLE\n");
    serial64_write("PHASE 19 CPU FOUNDATION PASS\n");
    serial64_write("PHASE 20 PHYSICAL MEMORY PASS\n");
    serial64_write("PHASE 21 VIRTUAL MEMORY PASS\n");
    serial64_write("PHASE 22 HEAP PASS\nPHASE 23 LOCAL APIC PASS\n");
    serial64_write("PHASE 18 X86_64 UEFI BOOT PASS\n");
    halt64();
}
