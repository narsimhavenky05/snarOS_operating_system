/* Stage 2: loaded at 0x8000; E820, EDD kernel load, A20, protected mode. */
.intel_syntax noprefix
.code16
.section .text
.include "boot/layout.inc"
.ifndef KERNEL_SECTORS
.error "KERNEL_SECTORS must be supplied by Make"
.endif
.if KERNEL_SECTORS < 1 || KERNEL_SECTORS > ((KERNEL_LIMIT-KERNEL_ADDR)/512)
.error "Kernel exceeds conventional-memory load window"
.endif
.global _start
_start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    cld
    sti
    mov byte ptr [drive], dl

    /* Ensure the stack and kernel loading region are in base RAM. */
    int 0x12
    push ax
    xor ax, ax
    mov ds, ax
    mov es, ax
    pop ax
    cmp ax, STACK_TOP / 1024
    jb memory_error

    /* Header magic is published only after a complete map. */
    mov dword ptr [MAP_ADDR], 0
    mov dword ptr [MAP_ADDR+4], 0
    mov word ptr [calls_left], 256
    xor ebx, ebx
    mov di, MAP_ENTRIES
e820_next:
    cmp dword ptr [MAP_ADDR+4], MAP_MAX
    jae map_error
    dec word ptr [calls_left]
    jz map_error
    mov dword ptr [di+20], 1
    mov eax, 0xE820
    mov edx, MAP_MAGIC
    mov ecx, E820_ENTRY
    push ds
    push es
    push di
    int 0x15
    pop di
    pop es
    pop ds
    jc map_error
    cmp eax, MAP_MAGIC
    jne map_error
    cmp ecx, 20
    jb map_error
    je e820_legacy
    cmp ecx, 24
    jne map_error
    jmp e820_attrs
e820_legacy:
    mov dword ptr [di+20], 1
e820_attrs:
    test dword ptr [di+20], 1
    jz e820_continue
    mov eax, dword ptr [di+8]
    or eax, dword ptr [di+12]
    jz e820_continue
    inc dword ptr [MAP_ADDR+4]
    add di, E820_ENTRY
e820_continue:
    test ebx, ebx
    jnz e820_next
    cmp dword ptr [MAP_ADDR+4], 0
    je map_error
    mov dword ptr [MAP_ADDR], MAP_MAGIC

    /* Read one sector per EDD call: never cross a 64 KiB DMA boundary. */
    mov word ptr [remaining], KERNEL_SECTORS
load_next:
    mov word ptr [dap+2], 1
    mov si, OFFSET dap
    mov dl, byte ptr [drive]
    mov ah, 0x42
    push ds
    int 0x13
    pop ds
    jc disk_error
    add word ptr [dap+6], 0x20
    inc dword ptr [dap+8]
    dec word ptr [remaining]
    jnz load_next

    /* Enable and verify A20. The BIOS method may be unsupported. */
    mov ax, 0x2401
    int 0x15
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    call a20_test
    test ax, ax
    jnz enter_pm
    in al, 0x92
    or al, 2
    and al, 0xFE
    out 0x92, al
    call a20_test
    test ax, ax
    jz a20_error

enter_pm:
    cli
    cld
    lgdt [gdtr]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    ljmp 0x08, protected_mode

/* Compare two scratch bytes exactly 1 MiB apart. Restore both bytes.
   This is for the QEMU PC target with usable RAM above 1 MiB. */
a20_test:
    push ds
    push es
    push bx
    xor ax, ax
    mov ds, ax
    mov ax, 0xFFFF
    mov es, ax
    mov bl, byte ptr ds:[0x0600]
    mov bh, byte ptr es:[0x0610]
    mov byte ptr ds:[0x0600], 0
    mov byte ptr es:[0x0610], 0xFF
    xor ax, ax
    cmp byte ptr ds:[0x0600], 0
    sete al
    mov byte ptr es:[0x0610], bh
    mov byte ptr ds:[0x0600], bl
    pop bx
    pop es
    pop ds
    ret

memory_error:
    mov si, OFFSET msg_memory
    jmp print
map_error:
    mov si, OFFSET msg_map
    jmp print
disk_error:
    mov si, OFFSET msg_disk
    jmp print
a20_error:
    mov si, OFFSET msg_a20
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

.code32
protected_mode:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, STACK_TOP
    mov eax, KERNEL_ADDR
    jmp eax

.balign 8
gdt:
    .quad 0
    .quad 0x00CF9A000000FFFF
    .quad 0x00CF92000000FFFF
gdt_end:
gdtr:
    .word gdt_end - gdt - 1
    .long gdt

drive: .byte 0
calls_left: .word 0
remaining: .word 0
.balign 4
dap:
    .byte 0x10, 0
    .word 1, 0, KERNEL_ADDR / 16
    .long 1 + STAGE2_SECTORS, 0
msg_memory: .asciz "snarOS: insufficient conventional memory"
msg_map: .asciz "snarOS: invalid or incomplete E820 memory map"
msg_disk: .asciz "snarOS: kernel EDD read failed"
msg_a20: .asciz "snarOS: A20 verification failed"

.org STAGE2_SECTORS * 512
