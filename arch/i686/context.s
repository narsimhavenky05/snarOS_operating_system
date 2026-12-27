.intel_syntax noprefix
.code32
.section .text
/* Real register preservation check across task_yield; standard C ABI.
   Four pushes preserve entry alignment; reserve 12 before the call so
   ESP is 16-byte aligned at the call site. */
.global task_register_probe
.type task_register_probe,@function
task_register_probe:
    push ebp
    push ebx
    push esi
    push edi
    sub esp, 12
    mov ebp, 0x13579BDF
    mov ebx, 0x2468ACE0
    mov esi, 0x11223344
    mov edi, 0x55667788
    call task_yield
    cmp eax, 1
    jne .probe_fail
    cmp ebp, 0x13579BDF
    jne .probe_fail
    cmp ebx, 0x2468ACE0
    jne .probe_fail
    cmp esi, 0x11223344
    jne .probe_fail
    cmp edi, 0x55667788
    jne .probe_fail
    mov eax, 1
    jmp .probe_done
.probe_fail:
    xor eax, eax
.probe_done:
    add esp, 12
    pop edi
    pop esi
    pop ebx
    pop ebp
    ret
.size task_register_probe, .-task_register_probe
/* IRQ0-only handshake. No INT, HLT, calls or voluntary yield.
   The root must regain CPU time to set task_probe_release. DF=1 is
   legal here: interrupt stubs CLD before C and IRETD restores it. */
.extern task_probe_entered
.extern task_probe_release
.global task_irq_register_probe
.type task_irq_register_probe,@function
task_irq_register_probe:
    push ebp
    push ebx
    push esi
    push edi
    mov eax, 0x11223344
    mov ecx, 0x22334455
    mov edx, 0x33445566
    mov ebx, 0x44556677
    mov esi, 0x55667788
    mov edi, 0x66778899
    mov ebp, 0x778899AA
    std
    mov DWORD PTR [task_probe_entered], 1
.irq_wait:
    cmp DWORD PTR [task_probe_release], 0
    je .irq_wait
    pushfd
    cmp eax, 0x11223344
    jne .irq_fail
    cmp ecx, 0x22334455
    jne .irq_fail
    cmp edx, 0x33445566
    jne .irq_fail
    cmp ebx, 0x44556677
    jne .irq_fail
    cmp esi, 0x55667788
    jne .irq_fail
    cmp edi, 0x66778899
    jne .irq_fail
    cmp ebp, 0x778899AA
    jne .irq_fail
    pop eax
    and eax, 0x600
    cmp eax, 0x600
    jne .irq_flags_fail
    mov eax, 1
    jmp .irq_done
.irq_fail:
    add esp, 4
.irq_flags_fail:
    xor eax, eax
.irq_done:
    cld
    pop edi
    pop esi
    pop ebx
    pop ebp
    ret
.size task_irq_register_probe, .-task_irq_register_probe
.section .note.GNU-stack,"",@progbits
