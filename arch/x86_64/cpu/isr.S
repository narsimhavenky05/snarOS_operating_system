#include "cpu64_vectors.h"
.text
.altmacro
.macro ISR number
.Lisr_\number:
    .if !CPU64_VECTOR_HAS_ERROR(\number)
        pushq $0
    .endif
    pushq $\number
    jmp .Lisr_common
.endm
.set vector,0
.rept 256
ISR %vector
.set vector,vector+1
.endr

.Lisr_common:
    pushq %rax
    pushq %rcx
    pushq %rdx
    pushq %rbx
    pushq %rbp
    pushq %rsi
    pushq %rdi
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    cld
    /* RBX is already saved; SysV requires the C callee to preserve RBX.
       Align before CALL independently of the interrupted RSP. */
    movq %rsp,%rbx
    movq %rsp,%rdi
    andq $-16,%rsp
    call cpu64_dispatch
    movq %rbx,%rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rdi
    popq %rsi
    popq %rbp
    popq %rbx
    popq %rdx
    popq %rcx
    popq %rax
    addq $16,%rsp
    iretq

/* Relative offsets preserve the Phase 18 relocation-free ELF convention. */
.section .rodata,"a",@progbits
.balign 4
.globl cpu64_isr_offsets
.hidden cpu64_isr_offsets
.type cpu64_isr_offsets,@object
cpu64_isr_offsets:
.macro OFFSET number
    .long .Lisr_\number - cpu64_isr_offsets
.endm
.set vector,0
.rept 256
OFFSET %vector
.set vector,vector+1
.endr
.size cpu64_isr_offsets,.-cpu64_isr_offsets
.section .note.GNU-stack,"",@progbits
