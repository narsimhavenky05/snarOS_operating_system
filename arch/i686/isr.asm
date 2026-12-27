bits 32

section .text
extern interrupt_dispatch

; CPU-pushed error codes are present for these exception vectors.
; Never use INT n to simulate an exception that normally pushes an error.
%macro ISR 1
isr_%1:
    %if %1 = 8 || %1 = 10 || %1 = 11 || %1 = 12 || %1 = 13 || %1 = 14 || %1 = 17 || %1 = 21 || %1 = 29 || %1 = 30
        ; The CPU already pushed an error code.
    %else
        push dword 0
    %endif
    push dword %1
    jmp isr_common
%endmacro

%assign vector 0
%rep 256
    ISR vector
    %assign vector vector + 1
%endrep

isr_common:
    ; Phase 7: flat ring-0 segments only. Ring-3 transitions come later.
    pushad
    cld

    ; Pass the current frame, then use the dispatcher-selected frame.
    mov ebx, esp
    and esp, 0xFFFFFFF0
    sub esp, 12
    push ebx
    call interrupt_dispatch
    mov esp, eax

    popad
    add esp, 8          ; Remove vector and real/synthetic error code.
    iretd               ; Restores EIP, CS and EFLAGS.

global exception_breakpoint_probe
exception_breakpoint_probe:
    ; Verify that the returning handler preserves all seven GPRs and DF.
    push ebx
    push esi
    push edi
    push ebp

    mov eax, 0x11223344
    mov ecx, 0x22334455
    mov edx, 0x33445566
    mov ebx, 0x44556677
    mov esi, 0x55667788
    mov edi, 0x66778899
    mov ebp, 0x778899AA
    std
    int3
    pushfd

    cmp eax, 0x11223344
    jne .fail
    cmp ecx, 0x22334455
    jne .fail
    cmp edx, 0x33445566
    jne .fail
    cmp ebx, 0x44556677
    jne .fail
    cmp esi, 0x55667788
    jne .fail
    cmp edi, 0x66778899
    jne .fail
    cmp ebp, 0x778899AA
    jne .fail
    pop eax
    test eax, 0x400
    jz .flags_fail
    cld
    mov eax, 1
    jmp .finish
.fail:
    add esp, 4
.flags_fail:
    cld
    xor eax, eax
.finish:
    pop ebp
    pop edi
    pop esi
    pop ebx
    ret

global exception_test_ud
exception_test_ud:
    ud2
    ret

global exception_test_de
exception_test_de:
    mov eax, 1
    xor edx, edx
    xor ecx, ecx
    div ecx
    ret

global exception_test_gp
exception_test_gp:
    ; Phase 6A GDT: null, code 0x08, data 0x10; 0x18 is invalid.
    mov ax, 0x18
    mov ds, ax
    ret

section .rodata
align 4
global isr_stub_table
isr_stub_table:

%macro ISR_ADDRESS 1
    dd isr_%1
%endmacro

%assign vector 0
%rep 256
    ISR_ADDRESS vector
    %assign vector vector + 1
%endrep

section .note.GNU-stack noalloc noexec nowrite progbits
