/* i386 SysV ABI cooperative switch, with interrupts already disabled.
   C owns scheduling state and restores each continuation's interrupt flag. */
.intel_syntax noprefix
.code32
.section .text
.global task_context_switch
.type task_context_switch,@function
task_context_switch:
    mov eax, [esp + 4]       /* pointer to outgoing saved stack pointer */
    mov edx, [esp + 8]       /* incoming saved stack pointer */
    push ebp
    push ebx
    push esi
    push edi
    mov [eax], esp
    mov esp, edx
    pop edi
    pop esi
    pop ebx
    pop ebp
    ret                     /* resumes saved EIP or enters task_bootstrap */
.size task_context_switch, .-task_context_switch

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
.section .note.GNU-stack,"",@progbits
