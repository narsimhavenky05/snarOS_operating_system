.section .text.entry,"ax",@progbits
.globl kernel64_entry
.type kernel64_entry,@function
kernel64_entry:
    cli
    cld
    xor %ebp,%ebp
    call kernel64_main
1:  cli
    hlt
    jmp 1b
.size kernel64_entry,.-kernel64_entry
.section .note.GNU-stack,"",@progbits
