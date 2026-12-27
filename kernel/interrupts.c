#include "interrupts.h"
#include "pic.h"
#include "keyboard.h"
#include "timer.h"
#include "vmm.h"
#include "task.h"
#include "serial.h"
#include <stddef.h>

#define IDT_COUNT 256u
#define KERNEL_CODE_SELECTOR 0x08u
#define INTERRUPT_GATE 0x8Eu

#ifndef SNAROS_EXCEPTION_TEST
#define SNAROS_EXCEPTION_TEST 0
#endif
#if SNAROS_EXCEPTION_TEST < 0 || SNAROS_EXCEPTION_TEST > 6
#error Invalid SNAROS_EXCEPTION_TEST
#endif

typedef struct __attribute__((packed)) {
    unsigned short offset_low;
    unsigned short selector;
    unsigned char zero;
    unsigned char flags;
    unsigned short offset_high;
} idt_gate;

typedef struct __attribute__((packed)) {
    unsigned short limit;
    unsigned int base;
} idtr;

_Static_assert(sizeof(unsigned int) == 4, "Requires 32-bit integers");
_Static_assert(sizeof(void *) == 4, "Requires 32-bit x86");
_Static_assert(sizeof(idt_gate) == 8, "Invalid 32-bit IDT gate");
_Static_assert(sizeof(idtr) == 6, "Invalid 32-bit IDTR");
_Static_assert(sizeof(interrupt_frame) == 52, "Invalid interrupt frame size");
_Static_assert(offsetof(interrupt_frame, vector) == 32, "Invalid vector offset");
_Static_assert(offsetof(interrupt_frame, error_code) == 36, "Invalid error offset");
_Static_assert(offsetof(interrupt_frame, eip) == 40, "Invalid EIP offset");

extern const unsigned int isr_stub_table[IDT_COUNT];
extern int exception_breakpoint_probe(void);
extern void exception_test_ud(void);
extern void exception_test_de(void);
extern void exception_test_gp(void);

static idt_gate idt[IDT_COUNT] __attribute__((aligned(16)));
static volatile unsigned int breakpoint_count;
static volatile unsigned int panic_active;

static const char *const exception_names[32] = {
    "Divide error (#DE)", "Debug (#DB)", "Non-maskable interrupt (NMI)",
    "Breakpoint (#BP)", "Overflow (#OF)", "BOUND range exceeded (#BR)",
    "Invalid opcode (#UD)", "Device not available (#NM)",
    "Double fault (#DF)", "Reserved vector 9",
    "Invalid TSS (#TS)", "Segment not present (#NP)",
    "Stack-segment fault (#SS)", "General protection (#GP)",
    "Page fault (#PF)", "Reserved vector 15",
    "x87 floating-point exception (#MF)", "Alignment check (#AC)",
    "Machine check (#MC)", "SIMD floating-point exception (#XM)",
    "Virtualization exception (#VE)", "Control protection (#CP)",
    "Reserved vector 22", "Reserved vector 23", "Reserved vector 24",
    "Reserved vector 25", "Reserved vector 26", "Reserved vector 27",
    "Hypervisor injection (#HV)", "VMM communication (#VC)",
    "Security exception (#SX)", "Reserved vector 31"
};

/* Avoid editor and terminal state entirely during panic. */
#define VGA ((volatile unsigned short *)0xB8000u)
static unsigned int panic_pos;
static unsigned char panic_color;

static void panic_text(const char *text)
{
    serial_write(text);
    while (*text && panic_pos < 80u * 25u) {
        unsigned char c = (unsigned char)*text++;
        if (c == '\n') panic_pos += 80u - panic_pos % 80u;
        else VGA[panic_pos++] = ((unsigned short)panic_color << 8) | c;
    }
}

static void panic_hex(unsigned int value)
{
    static const char digits[] = "0123456789ABCDEF";
    char s[11] = "0x00000000";
    for (unsigned int i = 0; i < 8; ++i)
        s[9 - i] = digits[(value >> (i * 4)) & 15u];
    panic_text(s);
}

static void field(const char *name, unsigned int value)
{
    panic_text(name);
    panic_hex(value);
    panic_text("  ");
}

static __attribute__((noreturn)) void halt_forever(void)
{
    __asm__ volatile ("cli" ::: "memory");
    for (;;) __asm__ volatile ("hlt" ::: "memory");
}

static void panic_header(void)
{
    __asm__ volatile ("cli" ::: "memory");
    if (panic_active) halt_forever();
    panic_active = 1;
    serial_write("SNAROS P16 PANIC\n");
    panic_color = 0x4F;
    panic_pos = 0;
    for (unsigned int i = 0; i < 80u * 25u; ++i)
        VGA[i] = ((unsigned short)panic_color << 8) | ' ';
    panic_text("                    snarOS KERNEL PANIC\n");
    panic_text("======================================================================\n\n");
}

__attribute__((noreturn)) void interrupts_panic(const char *why)
{
    panic_header();
    panic_text(why);
    panic_text("\n\nCPU halted. Restart QEMU to recover.\n");
    serial_write("SNAROS P16 HALTED\n");
    halt_forever();
}

static __attribute__((noreturn)) void panic_exception(const interrupt_frame *f)
{
    panic_header();
    panic_text(f->vector < 32u ? exception_names[f->vector] :
                                 "Unexpected interrupt vector");
    panic_text("\n\n");
    field("VECTOR=", f->vector);
    field("ERROR=", f->error_code);
    panic_text("\n");
    field("EIP=", f->eip);
    field("CS=", f->cs);
    panic_text("\n");
    field("EFLAGS=", f->eflags);
    field("ESP(entry)=", f->esp_saved + 20u);
    panic_text("\n\n");
    field("EAX=", f->eax); field("EBX=", f->ebx); panic_text("\n");
    field("ECX=", f->ecx); field("EDX=", f->edx); panic_text("\n");
    field("ESI=", f->esi); field("EDI=", f->edi); panic_text("\n");
    field("EBP=", f->ebp); panic_text("\n");

    if (f->vector == 14u) {
        unsigned int cr2;
        __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
        field("CR2=", cr2);
        panic_text("\n");
        panic_text((f->error_code & 1u) ? "Protection violation" : "Page not present");
        panic_text((f->error_code & 2u) ? " | write" : " | read");
        panic_text((f->error_code & 4u) ? " | user" : " | supervisor");
        if (f->error_code & 8u) panic_text(" | reserved bit");
        if (f->error_code & 16u) panic_text(" | instruction fetch");
        panic_text("\n");
    }

    panic_text("\nFatal exception. CPU halted; restart QEMU to recover.\n");
    serial_write("SNAROS P16 HALTED\n");
    halt_forever();
}

interrupt_frame *interrupt_dispatch(interrupt_frame *frame)
{
    if (frame->vector == 3u) {
        ++breakpoint_count;
        return frame;
    }
    if (frame->vector == TASK_SCHEDULE_VECTOR)
        return task_schedule_trap(frame);
    if (frame->vector >= PIC_IRQ_BASE &&
        frame->vector < PIC_IRQ_BASE + PIC_IRQ_COUNT) {
        unsigned int irq = frame->vector - PIC_IRQ_BASE;
        if (!pic_begin_irq(irq)) return frame;

        if (irq == 0u) timer_irq_handler();
        else if (irq == 1u) keyboard_irq_handler();
        else pic_mask_irq(irq);

        /* Acknowledge the physical IRQ before changing the running task.
           Software INT 0x30 is not a PIC interrupt and gets no EOI. */
        pic_end_irq(irq);
        return irq == 0u ? task_schedule_tick(frame) : frame;
    }

    panic_exception(frame);
}

void interrupts_initialize(void)
{
    idtr descriptor, readback;
    __asm__ volatile ("cli" ::: "memory");
    breakpoint_count = 0;
    panic_active = 0;

    for (unsigned int i = 0; i < IDT_COUNT; ++i) {
        unsigned int address = isr_stub_table[i];
        idt[i].offset_low = (unsigned short)address;
        idt[i].selector = KERNEL_CODE_SELECTOR;
        idt[i].zero = 0;
        idt[i].flags = INTERRUPT_GATE;
        idt[i].offset_high = (unsigned short)(address >> 16);
    }

    descriptor.limit = (unsigned short)(sizeof(idt) - 1u);
    descriptor.base = (unsigned int)idt;
    __asm__ volatile ("lidt %0" : : "m"(descriptor) : "memory");
    __asm__ volatile ("sidt %0" : "=m"(readback) : : "memory");

    if (readback.limit != descriptor.limit || readback.base != descriptor.base)
        interrupts_panic("IDTR readback mismatch");

    if (!exception_breakpoint_probe() || breakpoint_count != 1u)
        interrupts_panic("Recoverable INT3/register preservation self-test failed");
}

void interrupts_run_configured_test(void)
{
#if SNAROS_EXCEPTION_TEST == 1
    exception_test_ud();
    interrupts_panic("Invalid opcode test unexpectedly returned");
#elif SNAROS_EXCEPTION_TEST == 2
    exception_test_de();
    interrupts_panic("Divide error test unexpectedly returned");
#elif SNAROS_EXCEPTION_TEST == 3
    exception_test_gp();
    interrupts_panic("General protection test unexpectedly returned");
#elif SNAROS_EXCEPTION_TEST == 4
    /* Unmapped null page: use inline asm, not undefined C null dereference. */
    __asm__ volatile ("movl (%0), %%eax" : : "r"(0u) : "eax", "memory");
    interrupts_panic("Not-present page fault test unexpectedly returned");
#elif SNAROS_EXCEPTION_TEST == 5
    if (!vmm_alloc_page_at(VMM_BASE, 0))
        interrupts_panic("Could not prepare read-only page fault test");
    __asm__ volatile ("movl $0x12345678, (%0)" : : "r"(VMM_BASE) : "memory");
    interrupts_panic("Write protection fault test unexpectedly returned");
#elif SNAROS_EXCEPTION_TEST == 6
    task_run_guard_test();
    interrupts_panic("Task guard test unexpectedly returned");
#endif
}

void interrupts_enable(void)
{
    __asm__ volatile ("sti" ::: "memory");
}
