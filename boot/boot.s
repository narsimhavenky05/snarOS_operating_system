/* Stage 1: BIOS executes this 512-byte sector at physical 0x7C00. */
.intel_syntax noprefix
.code16
.section .text
.include "boot/layout.inc"
.global _start
_start:
    ljmp 0, normalized
normalized:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    cld
    sti
    mov byte ptr [drive], dl

    /* Require Enhanced Disk Drive (EDD) LBA reads on the boot disk. */
    mov ah, 0x41
    mov bx, 0x55AA
    int 0x13
    pushf
    xor ax, ax
    mov ds, ax
    popf
    jc disk_error
    cmp bx, 0xAA55
    jne disk_error
    test cx, 1
    jz disk_error

    mov si, OFFSET dap
    mov dl, byte ptr [drive]
    mov ah, 0x42
    int 0x13
    pushf
    xor ax, ax
    mov ds, ax
    popf
    jc disk_error
    mov dl, byte ptr [drive]
    ljmp 0, STAGE2_ADDR

disk_error:
    mov si, OFFSET error_text
print:
    cld
    lodsb
    test al, al
    jz halt
    mov ah, 0x0E
    mov bx, 7
    push si
    push ds
    int 0x10
    pop ds
    pop si
    jmp print
halt:
    cli
    hlt
    jmp halt

drive: .byte 0
error_text: .asciz "snarOS: stage 1 EDD read failed"
.balign 4
dap:
    .byte 0x10, 0
    .word STAGE2_SECTORS, 0, STAGE2_ADDR / 16
    .long 1, 0

.org 510
.word 0xAA55
