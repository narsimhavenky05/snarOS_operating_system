.text
.globl handoff64
.type handoff64,@function
/* SysV from GCC: RDI entry, RSI boot-info, RDX stack top. */
handoff64:
    cli
    cld
    mov %rdi,%rax
    mov %rsi,%rdi
    mov %rdx,%rsp
    and $-16,%rsp
    xor %ebp,%ebp
    jmp *%rax
.size handoff64,.-handoff64
/* Force a real PE DIR64 relocation, checked at firmware entry. */
.section .data,"aw"
.balign 8
.globl efi_relocation_probe
efi_relocation_probe:
    .quad efi_main
.section .note.GNU-stack,"",@progbits
