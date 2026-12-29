#ifndef SNAROS_CPU64_H
#define SNAROS_CPU64_H
#include <stdint.h>
#include <stddef.h>
#include "boot64.h"
#include "cpu64_vectors.h"

#define CPU64_IDT_COUNT 256u
#define CPU64_GDT_WORDS 7u
#define CPU64_IST_BYTES (16u * 1024u)
#define CPU64_IST_COUNT 4u

struct cpu64_table_ptr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

struct cpu64_tss {
    uint32_t reserved0;
    uint64_t rsp[3];
    uint64_t reserved1;
    uint64_t ist[7];
    uint64_t reserved2;
    uint16_t reserved3, io_map_base;
} __attribute__((packed));

struct cpu64_gate {
    uint16_t offset_low, selector;
    uint8_t ist, attributes;
    uint16_t offset_mid;
    uint32_t offset_high, reserved;
} __attribute__((packed));

/* The CPU saves five 8-byte words even for same-CPL interrupts in long mode.
   Assembly normalizes vector/error and saves all integer GPRs except RSP
   (which is already present in the CPU's frame). */
struct cpu64_frame {
    uint64_t r15,r14,r13,r12,r11,r10,r9,r8;
    uint64_t rdi,rsi,rbp,rbx,rdx,rcx,rax;
    uint64_t vector,error,rip,cs,rflags,rsp,ss;
};
_Static_assert(sizeof(struct cpu64_table_ptr)==10,"GDTR/IDTR ABI");
_Static_assert(sizeof(struct cpu64_tss)==104,"TSS ABI");
_Static_assert(offsetof(struct cpu64_tss,rsp)==4,"TSS RSP ABI");
_Static_assert(offsetof(struct cpu64_tss,ist)==36,"TSS IST ABI");
_Static_assert(offsetof(struct cpu64_tss,io_map_base)==102,"TSS I/O map ABI");
_Static_assert(sizeof(struct cpu64_gate)==16,"IDT gate ABI");
_Static_assert(offsetof(struct cpu64_gate,offset_high)==8,"IDT gate offset");
_Static_assert(sizeof(struct cpu64_frame)==176,"ISR ABI");
_Static_assert(offsetof(struct cpu64_frame,r15)==0 && offsetof(struct cpu64_frame,rax)==112,"GPR offsets");
_Static_assert(offsetof(struct cpu64_frame,vector)==120 && offsetof(struct cpu64_frame,error)==128,"vector/error offsets");
_Static_assert(offsetof(struct cpu64_frame,rip)==136 && offsetof(struct cpu64_frame,cs)==144,"IP/CS offsets");
_Static_assert(offsetof(struct cpu64_frame,rflags)==152 && offsetof(struct cpu64_frame,rsp)==160 && offsetof(struct cpu64_frame,ss)==168,"CPU frame offsets");

struct cpu64_tss_descriptor { uint64_t low,high; };
struct cpu64_tss_descriptor cpu64_encode_tss(uint64_t base);
struct cpu64_gate cpu64_encode_gate(uint64_t handler,unsigned ist);
uint64_t cpu64_gate_address(const struct cpu64_gate *gate);
unsigned cpu64_vector_ist(unsigned vector);
int cpu64_range_contains(uint64_t start,uint64_t end,uint64_t at,uint64_t bytes);
int cpu64_address_canonical48(uint64_t address);
int cpu64_initialize(const struct boot64 *boot);
int cpu64_self_test(void);
__attribute__((noreturn)) void cpu64_run_fatal_test(unsigned variant);
struct cpu64_frame *cpu64_dispatch(struct cpu64_frame *frame);
void cpu64_user_prepare(void);
void cpu64_set_rsp0(uint64_t);
#endif
