#include "cpu64_vectors.h"
.text
.globl cpu64_load_tables
.type cpu64_load_tables,@function
/* RDI=GDTR, RSI=IDTR. IF=0. Reload CS before using our IDT. */
cpu64_load_tables:
    cli
    lgdt (%rdi)
    pushq $CPU64_CODE_SELECTOR
    leaq .Lnew_cs(%rip),%rax
    pushq %rax
    lretq
.Lnew_cs:
    movw $CPU64_DATA_SELECTOR,%ax
    movw %ax,%ds
    movw %ax,%es
    movw %ax,%ss
    xor %eax,%eax
    movw %ax,%fs
    movw %ax,%gs
    movw $CPU64_TSS_SELECTOR,%ax
    ltr %ax
    lidt (%rsi)
    ret
.size cpu64_load_tables,.-cpu64_load_tables
.section .note.GNU-stack,"",@progbits
