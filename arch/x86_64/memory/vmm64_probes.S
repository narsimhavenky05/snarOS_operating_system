.text
.global vmm64_probe_read, vmm64_read_fault, vmm64_read_resume
.hidden vmm64_probe_read, vmm64_read_fault, vmm64_read_resume
vmm64_probe_read:
vmm64_read_fault:
    movq (%rdi), %rax
vmm64_read_resume:
    ret
.global vmm64_probe_write, vmm64_write_fault, vmm64_write_resume
.hidden vmm64_probe_write, vmm64_write_fault, vmm64_write_resume
vmm64_probe_write:
vmm64_write_fault:
    movq %rsi, (%rdi)
vmm64_write_resume:
    ret
.global vmm64_probe_nx, vmm64_nx_resume
.hidden vmm64_probe_nx, vmm64_nx_resume
vmm64_probe_nx:
    jmp *%rdi
vmm64_nx_resume:
    ret
.section .note.GNU-stack,"",@progbits
