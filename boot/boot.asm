bits 16
org 0x7C00

start:
    cli

    ; Save BIOS boot drive
    mov [boot_drive], dl

    ; Set ES = 0
    xor ax, ax
    mov es, ax

    ; Load kernel from disk
    ; Kernel starts at sector 2
    ; KERNEL_SECTORS will be supplied by the build system
    mov ah, 0x02
    mov al, KERNEL_SECTORS
    mov ch, 0
    mov cl, 2
    mov dh, 0
    mov dl, [boot_drive]

    ; Load kernel at physical address 0x1000
    mov bx, 0x1000
    int 0x13

    ; Check for disk read error
    jc disk_error

    ; Load GDT
    lgdt [gdt_descriptor]

    ; Enter protected mode
    mov eax, cr0
    or eax, 0x1
    mov cr0, eax

    ; Far jump to flush CPU pipeline
    jmp 0x08:protected_mode


disk_error:
    mov si, error_message

.print_error:
    lodsb
    test al, al
    jz .halt

    mov ah, 0x0E
    int 0x10
    jmp .print_error

.halt:
    cli
    hlt
    jmp .halt


bits 32

protected_mode:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    ; Set up stack
    mov esp, 0x90000

    ; Jump to loaded kernel
    jmp 0x1000


boot_drive:
    db 0

error_message:
    db "Disk read error!", 0


gdt_start:

gdt_null:
    dq 0

gdt_code:
    dw 0xFFFF
    dw 0
    db 0
    db 10011010b
    db 11001111b
    db 0

gdt_data:
    dw 0xFFFF
    dw 0
    db 0
    db 10010010b
    db 11001111b
    db 0

gdt_end:

gdt_descriptor:
    dw gdt_end - gdt_start - 1
    dd gdt_start


times 510 - ($ - $$) db 0
dw 0xAA55
