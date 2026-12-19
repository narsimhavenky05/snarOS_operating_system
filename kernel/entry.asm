
bits 32

section .text.entry

global _start

extern kernel_main
extern __bss_start
extern __bss_end

_start:

    cli
    cld

    ; Initialize stack
    mov esp, 0x90000
    and esp, 0xFFFFFFF0
    xor ebp, ebp

    ; Clear the BSS section
    mov edi, __bss_start
    mov ecx, __bss_end
    sub ecx, edi

    xor eax, eax
    rep stosb

    ; Enter the C kernel
    call kernel_main

.hang:

    cli
    hlt
    jmp .hang

section .note.GNU-stack noalloc noexec nowrite progbits
