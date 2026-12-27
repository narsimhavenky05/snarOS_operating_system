#include "cpu64_vectors.h"
.text
.globl cpu64_register_probe
.type cpu64_register_probe,@function
cpu64_register_probe:
    pushq %rbx
    pushq %rbp
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    pushq $0x13579bdf
    movabsq $0x1234010101010101,%rax
    movabsq $0x1234020202020202,%rcx
    movabsq $0x1234030303030303,%rdx
    movabsq $0x1234040404040404,%rbx
    movabsq $0x1234050505050505,%rbp
    movabsq $0x1234060606060606,%rsi
    movabsq $0x1234070707070707,%rdi
    movabsq $0x1234080808080808,%r8
    movabsq $0x1234090909090909,%r9
    movabsq $0x12340a0a0a0a0a0a,%r10
    movabsq $0x12340b0b0b0b0b0b,%r11
    movabsq $0x12340c0c0c0c0c0c,%r12
    movabsq $0x12340d0d0d0d0d0d,%r13
    movabsq $0x12340e0e0e0e0e0e,%r14
    movabsq $0x12340f0f0f0f0f0f,%r15
    std
    int3
.globl cpu64_probe_resume
.hidden cpu64_probe_resume
cpu64_probe_resume:
    cmpq .Lprobe_values+0(%rip),%rax
    jne .Lbad
    cmpq .Lprobe_values+8(%rip),%rcx
    jne .Lbad
    cmpq .Lprobe_values+16(%rip),%rdx
    jne .Lbad
    cmpq .Lprobe_values+24(%rip),%rbx
    jne .Lbad
    cmpq .Lprobe_values+32(%rip),%rbp
    jne .Lbad
    cmpq .Lprobe_values+40(%rip),%rsi
    jne .Lbad
    cmpq .Lprobe_values+48(%rip),%rdi
    jne .Lbad
    cmpq .Lprobe_values+56(%rip),%r8
    jne .Lbad
    cmpq .Lprobe_values+64(%rip),%r9
    jne .Lbad
    cmpq .Lprobe_values+72(%rip),%r10
    jne .Lbad
    cmpq .Lprobe_values+80(%rip),%r11
    jne .Lbad
    cmpq .Lprobe_values+88(%rip),%r12
    jne .Lbad
    cmpq .Lprobe_values+96(%rip),%r13
    jne .Lbad
    cmpq .Lprobe_values+104(%rip),%r14
    jne .Lbad
    cmpq .Lprobe_values+112(%rip),%r15
    jne .Lbad
    pushfq
    popq %rax
    andl $0x600,%eax
    cmpl $0x400,%eax
    jne .Lbad
    cmpq $0x13579bdf,(%rsp)
    jne .Lbad
    movl $1,%eax
    jmp .Ldone
.Lbad:
    xorl %eax,%eax
.Ldone:
    cld
    addq $8,%rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbp
    popq %rbx
    ret
.size cpu64_register_probe,.-cpu64_register_probe
.globl cpu64_ist_probe
.type cpu64_ist_probe,@function
cpu64_ist_probe:
    int $CPU64_IST_TEST_VECTOR
.globl cpu64_ist_resume
.hidden cpu64_ist_resume
cpu64_ist_resume:
    ret
.size cpu64_ist_probe,.-cpu64_ist_probe
.globl cpu64_fault_ud
.type cpu64_fault_ud,@function
cpu64_fault_ud:
    ud2
    ret
.size cpu64_fault_ud,.-cpu64_fault_ud
.globl cpu64_fault_de
.type cpu64_fault_de,@function
cpu64_fault_de:
    movl $1,%eax
    xorl %edx,%edx
    xorl %ecx,%ecx
    divq %rcx
    ret
.size cpu64_fault_de,.-cpu64_fault_de
.globl cpu64_fault_gp
.type cpu64_fault_gp,@function
cpu64_fault_gp:
    movw $0x38,%ax
    movw %ax,%ds
    ret
.size cpu64_fault_gp,.-cpu64_fault_gp
.section .rodata,"a",@progbits
.balign 8
.Lprobe_values:
    .quad 0x1234010101010101
    .quad 0x1234020202020202
    .quad 0x1234030303030303
    .quad 0x1234040404040404
    .quad 0x1234050505050505
    .quad 0x1234060606060606
    .quad 0x1234070707070707
    .quad 0x1234080808080808
    .quad 0x1234090909090909
    .quad 0x12340a0a0a0a0a0a
    .quad 0x12340b0b0b0b0b0b
    .quad 0x12340c0c0c0c0c0c
    .quad 0x12340d0d0d0d0d0d
    .quad 0x12340e0e0e0e0e0e
    .quad 0x12340f0f0f0f0f0f
.section .note.GNU-stack,"",@progbits
