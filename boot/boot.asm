
bits 16
org 0x7C00

%ifndef KERNEL_SECTORS
    %error "KERNEL_SECTORS is not defined"
%endif

%if KERNEL_SECTORS < 1 || KERNEL_SECTORS > 54
    %error "Kernel exceeds current bootloader memory limit"
%endif

start:
    cli

    ; Initialize real-mode environment
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    cld

    ; Preserve BIOS boot drive
    mov [boot_drive], dl

    sti

    ; Check BIOS Extended Disk Drive support
    mov ah, 0x41
    mov bx, 0x55AA
    mov dl, [boot_drive]
    int 0x13

    jc disk_error
    cmp bx, 0xAA55
    jne disk_error
    test cx, 1
    jz disk_error

    mov word [remaining_sectors], KERNEL_SECTORS

.load_kernel:

    mov byte [retry_count], 3

.retry:

    ; Read one sector using LBA
    mov word [dap_count], 1
    mov si, disk_address_packet
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13

    jnc .sector_loaded

    ; Reset disk before retrying
    xor ah, ah
    mov dl, [boot_drive]
    int 0x13

    dec byte [retry_count]
    jnz .retry

    jmp disk_error

.sector_loaded:

    ; Advance destination by 512 bytes
    add word [dap_offset], 512

    ; Advance disk LBA
    add dword [dap_lba], 1
    adc dword [dap_lba + 4], 0

    dec word [remaining_sectors]
    jnz .load_kernel

    cli

    ; Load Global Descriptor Table
    lgdt [gdt_descriptor]

    ; Enable protected mode
    mov eax, cr0
    or eax, 1
    mov cr0, eax

    jmp 0x08:protected_mode

disk_error:

    xor ax, ax
    mov ds, ax
    cld

    mov si, error_message

.print:

    lodsb
    test al, al
    jz .halt

    mov ah, 0x0E
    mov bx, 0x0007
    int 0x10

    jmp .print

.halt:

    cli
    hlt
    jmp .halt

align 4

disk_address_packet:

    db 0x10
    db 0

dap_count:
    dw 1

dap_offset:
    dw 0x1000

dap_segment:
    dw 0

dap_lba:
    dq 1

boot_drive:
    db 0

retry_count:
    db 0

remaining_sectors:
    dw 0

error_message:
    db "snarOS: Disk loading failed!", 0

align 8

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

bits 32

protected_mode:

    mov ax, 0x10

    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    mov esp, 0x90000
    xor ebp, ebp

    cld

    jmp 0x1000

times 510 - ($ - $$) db 0
dw 0xAA55
