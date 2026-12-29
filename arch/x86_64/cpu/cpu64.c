#include "cpu64.h"
#include "serial64.h"
#include "vmm64.h"
#include "apic64.h"
#include "platform64.h"
#include "task64.h"
#include "console64.h"
#include "user64.h"

/* Bootstrap CPU only. Firmware paging remains active; these objects live in
   the loader-reserved kernel image, not in UEFI pool allocations. */
static _Alignas(16) uint64_t gdt[CPU64_GDT_WORDS];
static _Alignas(16) struct cpu64_tss tss;
static _Alignas(16) struct cpu64_gate idt[CPU64_IDT_COUNT];
static _Alignas(4096) uint8_t ist_stacks[CPU64_IST_COUNT][CPU64_IST_BYTES];
static uint64_t stack_low, stack_high;
static volatile unsigned armed, completed, panic_active;
extern const int32_t cpu64_isr_offsets[CPU64_IDT_COUNT];
extern void cpu64_load_tables(const struct cpu64_table_ptr *, const struct cpu64_table_ptr *);
extern int cpu64_register_probe(void);
extern void cpu64_ist_probe(void);
extern void cpu64_fault_ud(void),cpu64_fault_de(void),cpu64_fault_gp(void);

static uint64_t flags64(void)
{
    uint64_t flags;
    __asm__ volatile("pushfq; popq %0":"=r"(flags)::"memory");
    return flags;
}
static void cpuid(uint32_t leaf,uint32_t result[4])
{
    __asm__ volatile("cpuid":"=a"(result[0]),"=b"(result[1]),
        "=c"(result[2]),"=d"(result[3]):"0"(leaf),"2"(0));
}
static void field(const char *name,uint64_t value)
{
    serial64_write(name);serial64_write("0x");serial64_hex(value);serial64_write("\n");
}
static uint64_t isr_address(unsigned i)
{
    return (uintptr_t)cpu64_isr_offsets+(uint64_t)(int64_t)cpu64_isr_offsets[i];
}
static int kernel_contains(const struct boot64 *b,const void *p,uint64_t bytes)
{
    return cpu64_range_contains(b->kernel_base,b->kernel_base+b->kernel_size,
                                (uintptr_t)p,bytes);
}
int cpu64_initialize(const struct boot64 *b)
{
    uint64_t cr4,rsp;
    uint32_t r[4];
    if(!b||b->stack_base>UINT64_MAX-b->stack_size||
       b->kernel_base>UINT64_MAX-b->kernel_size)return 0;
    __asm__ volatile("mov %%cr4,%0; mov %%rsp,%1":"=r"(cr4),"=r"(rsp));
    stack_low=b->stack_base;stack_high=stack_low+b->stack_size;
    /* CET and LA57 need a separately designed handoff contract. */
    if((flags64()&0x600u)||(cr4&((UINT64_C(1)<<23)|(UINT64_C(1)<<12)))||
       !cpu64_range_contains(stack_low,stack_high,rsp,1)||
       !kernel_contains(b,gdt,sizeof gdt)||!kernel_contains(b,&tss,sizeof tss)||
       !kernel_contains(b,idt,sizeof idt)||!kernel_contains(b,ist_stacks,sizeof ist_stacks))
        return 0;
    cpuid(0,r);
    if(r[0]<1)return 0;
    serial64_write("SNAROS P19 CPUID VENDOR ");
    unsigned order[]={1,3,2};
    for(unsigned i=0;i<3;i++)for(unsigned j=0;j<4;j++)
        serial64_char((char)(r[order[i]]>>(j*8)));
    serial64_write("\n");
    cpuid(1,r);
    if((r[3]&0x60u)!=0x60u)return 0; /* MSR + PAE */
    field("SNAROS P19 CPUID.1 EDX=",r[3]);
    cpuid(0x80000000u,r);
    if(r[0]<0x80000001u)return 0;
    cpuid(0x80000001u,r);
    if(!(r[3]&(1u<<29)))return 0;
    field("SNAROS P19 CPUID.80000001 EDX=",r[3]);
    serial64_write("SNAROS P19 CPU FEATURES OK\n");
    /* Present, accessed, flat ring-0 L-bit code and writable data. */
    gdt[0]=0;
    gdt[1]=UINT64_C(0x00af9b000000ffff);
    gdt[2]=UINT64_C(0x00cf93000000ffff);
    tss.rsp[0]=stack_high;
    tss.io_map_base=sizeof tss;
    for(unsigned i=0;i<CPU64_IST_COUNT;i++)
        tss.ist[i]=(uintptr_t)ist_stacks[i]+CPU64_IST_BYTES;
    struct cpu64_tss_descriptor td=cpu64_encode_tss((uintptr_t)&tss);
    gdt[3]=td.low;gdt[4]=td.high;
    gdt[5]=UINT64_C(0x00cff3000000ffff);
    gdt[6]=UINT64_C(0x00affb000000ffff);
    for(unsigned i=0;i<CPU64_IDT_COUNT;i++){
        uint64_t address=isr_address(i);
        if(!cpu64_address_canonical48(address)||
           !kernel_contains(b,(const void *)(uintptr_t)address,1))return 0;
        idt[i]=cpu64_encode_gate(address,cpu64_vector_ist(i));
        if(i==CPU64_SYSCALL_VECTOR)idt[i].attributes=0xee;
    }
    struct cpu64_table_ptr gdtr={sizeof gdt-1,(uintptr_t)gdt};
    struct cpu64_table_ptr idtr={sizeof idt-1,(uintptr_t)idt};
    struct cpu64_table_ptr gdtr_read,idtr_read;
    uint16_t cs,ss,tr;
    cpu64_load_tables(&gdtr,&idtr);
    __asm__ volatile("sgdt %0; sidt %1; str %2; mov %%cs,%3; mov %%ss,%4"
        :"=m"(gdtr_read),"=m"(idtr_read),"=r"(tr),"=r"(cs),"=r"(ss)::"memory");
    if(gdtr_read.limit!=gdtr.limit||gdtr_read.base!=gdtr.base||
       cs!=CPU64_CODE_SELECTOR||ss!=CPU64_DATA_SELECTOR||tr!=CPU64_TSS_SELECTOR||
       gdt[3]!=(td.low|(UINT64_C(2)<<40))||gdt[4]!=td.high)return 0;
    serial64_write("SNAROS P19 GDT TSS OK\n");
    if(idtr_read.limit!=idtr.limit||idtr_read.base!=idtr.base)return 0;
    for(unsigned i=0;i<CPU64_IDT_COUNT;i++)
        if(cpu64_gate_address(&idt[i])!=isr_address(i)||
           idt[i].selector!=CPU64_CODE_SELECTOR||idt[i].attributes!=(i==CPU64_SYSCALL_VECTOR?0xee:0x8e)||
           idt[i].ist!=cpu64_vector_ist(i)||idt[i].reserved)return 0;
    serial64_write("SNAROS P19 IDT OK\n");
    return 1;
}

static __attribute__((noreturn)) void panic(const struct cpu64_frame *f)
{
    __asm__ volatile("cli; cld":::"memory");
    if(panic_active)halt64();
    panic_active=1;
    serial64_write("SNAROS P19 PANIC\n");
    field("VECTOR=",f->vector);field("ERROR=",f->error);
    field("RIP=",f->rip);field("RSP=",f->rsp);
    field("CS=",f->cs);field("SS=",f->ss);field("RFLAGS=",f->rflags);
    field("FRAME=",(uintptr_t)f);
    field("RAX=",f->rax);field("RBX=",f->rbx);field("RCX=",f->rcx);field("RDX=",f->rdx);
    field("RSI=",f->rsi);field("RDI=",f->rdi);field("RBP=",f->rbp);
    field("R8=",f->r8);field("R9=",f->r9);field("R10=",f->r10);field("R11=",f->r11);
    field("R12=",f->r12);field("R13=",f->r13);field("R14=",f->r14);field("R15=",f->r15);
    if(f->vector==14){uint64_t cr2;__asm__ volatile("mov %%cr2,%0":"=r"(cr2));field("CR2=",cr2);}
    serial64_write("SNAROS P19 HALTED\n");halt64();
}
struct cpu64_frame *cpu64_dispatch(struct cpu64_frame *f)
{
    unsigned want=armed;
    uint64_t low=stack_low,high=stack_high,rip;
    /* This ELF is linked at zero and copied to a runtime base by UEFI.
       An ordinary external function address can be relaxed by ld into an
       absolute link-time offset. Form the actual address explicitly. */
    __asm__ volatile("leaq cpu64_probe_resume(%%rip),%0":"=r"(rip));
    unsigned vector=3,df=1;
    if(want==2){
        low=(uintptr_t)ist_stacks[3];high=low+CPU64_IST_BYTES;
        __asm__ volatile("leaq cpu64_ist_resume(%%rip),%0":"=r"(rip));
        vector=CPU64_IST_TEST_VECTOR;df=0;
    }
    if((want==1||want==2)&&f->vector==vector&&f->error==0&&f->rip==rip&&
       (uint16_t)f->cs==CPU64_CODE_SELECTOR&&(uint16_t)f->ss==CPU64_DATA_SELECTOR&&
       (f->rflags&0x602u)==(2u|(df<<10))&&!(flags64()&0x600u)&&
       cpu64_range_contains(low,high,(uintptr_t)f,sizeof *f)&&
       cpu64_range_contains(stack_low,stack_high,f->rsp,1)){
        completed=want;armed=0;return f;
    }
    if(f->vector==14&&vmm64_handle_fault(f))return f;
    if(task64_frame_valid(f)){
        int user=f->cs==CPU64_USER_CODE_SELECTOR;
        int bad_return=user&&(!cpu64_address_canonical48(f->rip)||!cpu64_address_canonical48(f->rsp));
        if(user){
            /* Do not return with IOPL/NT/VM/AC/TF or other unsupported state. */
            f->rflags=(f->rflags&UINT64_C(0xcd5))|UINT64_C(0x202);
            if(f->vector<32&&f->vector!=2&&f->vector!=8&&f->vector!=18)
                return task64_user_finish(f,2,f->vector,f->error);
            if(f->vector==CPU64_SYSCALL_VECTOR&&!f->error){
                if(bad_return)return task64_user_finish(f,2,13,0);
                return user64_syscall(f);
            }
        }
        if(!f->error){
            if(f->vector==IRQ64_TIMER){
                timer64_irq();if(!apic64_external_eoi(IRQ64_TIMER))panic(f);
                if(bad_return)return task64_user_finish(f,2,13,0);
                return task64_schedule(f,1);
            }
            if(f->vector==IRQ64_KEYBOARD){
                keyboard64_irq();if(!apic64_external_eoi(IRQ64_KEYBOARD))panic(f);
                if(bad_return)return task64_user_finish(f,2,13,0);
                return f;
            }
            if(f->vector==IRQ64_YIELD&&!user)return task64_schedule(f,0);
            if(f->vector==APIC64_SPURIOUS_VECTOR&&apic64_handle_irq(f)){
                if(bad_return)return task64_user_finish(f,2,13,0);
                return f;
            }
        }
    }
    if(f->vector>=32&&(uint16_t)f->cs==CPU64_CODE_SELECTOR&&(uint16_t)f->ss==CPU64_DATA_SELECTOR&&
       cpu64_range_contains(stack_low,stack_high,(uintptr_t)f,sizeof *f)&&
       cpu64_range_contains(stack_low,stack_high,f->rsp,1)&&apic64_handle_irq(f))return f;
    panic(f);
}
int cpu64_self_test(void)
{
    completed=0;armed=1;
    if(!cpu64_register_probe()||armed||completed!=1)return 0;
    serial64_write("SNAROS P19 BREAKPOINT OK\n");
    armed=2;
    cpu64_ist_probe();
    if(armed||completed!=2)return 0;
    serial64_write("SNAROS P19 IST OK\n");
    return 1;
}
void cpu64_run_fatal_test(unsigned variant)
{
    field("SNAROS P19 FATAL TEST=",variant);
    if(variant==1)cpu64_fault_ud();
    else if(variant==2)cpu64_fault_de();
    else if(variant==3)cpu64_fault_gp();
    serial64_write("SNAROS P19 FAIL FATAL TEST RETURNED\n");halt64();
}

void cpu64_set_rsp0(uint64_t top){tss.rsp[0]=top;}
/* Default deny unsupported entry mechanisms and extended register state.
   Preserve the existing integer-only kernel task ABI. BSP only. */
void cpu64_user_prepare(void)
{
    uint64_t f,cr0,cr4;uint32_t lo,hi,r[4];
    __asm__ volatile("pushfq; pop %0; cli":"=r"(f)::"memory");
    __asm__ volatile("rdmsr":"=a"(lo),"=d"(hi):"c"(0xc0000080u));
    lo&=~1u;
    __asm__ volatile("wrmsr"::"a"(lo),"d"(hi),"c"(0xc0000080u):"memory");
    cpuid(1,r);
    if(r[3]&(1u<<11))__asm__ volatile("wrmsr"::"a"(0u),"d"(0u),"c"(0x174u):"memory");
    __asm__ volatile("mov %%cr0,%0; mov %%cr4,%1":"=r"(cr0),"=r"(cr4));
    cr0|=8;cr4&=~((UINT64_C(1)<<16)|(UINT64_C(1)<<8));
    __asm__ volatile("mov %0,%%cr0; mov %1,%%cr4"::"r"(cr0),"r"(cr4):"memory");
    for(uint32_t n=0xc0000100u;n<=0xc0000102u;n++)
        __asm__ volatile("wrmsr"::"a"(0u),"d"(0u),"c"(n):"memory");
    if(f&512)__asm__ volatile("sti":::"memory");
}
