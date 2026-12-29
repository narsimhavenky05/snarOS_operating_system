/* Original standalone program. Custom snarOS int 0x80 ABI. */
.section .text
.global _start
_start:
    cmp $1,%rdi
    je read_kernel
    cmp $2,%rdi
    je write_text
    cmp $3,%rdi
    je exec_stack
    cmp $4,%rdi
    je forbidden_io
    cmp $5,%rdi
    je busy
    cmp $6,%rdi
    je guard
    mov %rsi,%r12
    cmpq $0,bss_value(%rip)
    jne fail
    cmpq $17,data_value(%rip)
    jne fail
    movq $99,data_value(%rip)
    movq $1,bss_value(%rip)
    mov $4,%eax
    int $0x80
    cmp $2,%rax
    jb fail
    mov $1,%eax
    xor %edi,%edi
    mov $1,%esi
    int $0x80
    cmp $-14,%rax
    jne fail
    mov $1,%eax
    mov %r12,%rdi
    mov $1,%esi
    int $0x80
    cmp $-14,%rax
    jne fail
    mov $1,%eax
    mov $257,%esi
    int $0x80
    cmp $-22,%rax
    jne fail
    mov $123,%eax
    int $0x80
    cmp $-38,%rax
    jne fail
    mov $3,%eax
    int $0x80
    cmpq $99,data_value(%rip)
    jne fail
    mov $5,%eax
    int $0x80
    test %rax,%rax
    jz fail
    mov $1,%eax
    lea message(%rip),%rdi
    mov $(message_end-message),%esi
    int $0x80
    cmp $(message_end-message),%rax
    jne fail
    mov $42,%edi
    jmp exit
read_kernel:
    mov (%rsi),%rax
    jmp fail
write_text:
    lea _start(%rip),%rax
    movb $0,(%rax)
    jmp fail
exec_stack:
    movb $0xc3,(%rsp)
    jmp *%rsp
forbidden_io:
    mov $0x80,%dx
    xor %eax,%eax
    outb %al,%dx
    jmp fail
busy:
    jmp busy
guard:
    movabs $0x8000000000+0x200000-5*4096,%rax
    mov (%rax),%rax
fail:
    mov $1,%edi
exit:
    mov $2,%eax
    int $0x80
    ud2
.section .rodata
message: .ascii "Hello from Ring 3 snarOS!\n"
message_end:
.section .data
.align 8
data_value: .quad 17
.section .bss
.align 8
bss_value: .skip 8
.section .note.GNU-stack,"",@progbits
