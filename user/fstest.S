/* Phase 44: explicit custom syscall ABI, not POSIX. Successful exit = 43. */
.section .text
.global _start
_start:
    mov $6,%eax
    lea read_path(%rip),%rdi
    mov $(read_end-read_path),%esi
    xor %edx,%edx
    int $0x80
    cmp $3,%rax
    jl fail
    mov %rax,%r12
    mov $7,%eax
    mov %r12,%rdi
    lea _start(%rip),%rsi
    mov $1,%edx
    int $0x80
    cmp $-14,%rax
    jne fail
    mov $7,%eax
    mov %r12,%rdi
    lea buf(%rip),%rsi
    mov $23,%edx
    int $0x80
    cmp $23,%rax
    jne fail
    lea read_value(%rip),%rsi
    lea buf(%rip),%rdi
    mov $23,%ecx
    cld
    repe cmpsb
    jne fail
    mov $10,%eax
    mov %r12,%rdi
    xor %esi,%esi
    int $0x80
    test %rax,%rax
    jne fail
    mov $9,%eax
    mov %r12,%rdi
    int $0x80
    test %rax,%rax
    jne fail
    mov $6,%eax
    lea write_path(%rip),%rdi
    mov $(write_end-write_path),%esi
    mov $1,%edx
    int $0x80
    cmp $3,%rax
    jl fail
    mov %rax,%r12
    mov $8,%eax
    mov %r12,%rdi
    xor %esi,%esi
    mov $1,%edx
    int $0x80
    cmp $-14,%rax
    jne fail
    mov $8,%eax
    mov %r12,%rdi
    lea payload(%rip),%rsi
    mov $(payload_end-payload),%edx
    int $0x80
    cmp $(payload_end-payload),%rax
    jne fail
    mov $9,%eax
    mov %r12,%rdi
    int $0x80
    test %rax,%rax
    jne fail
    mov $6,%eax
    lea write_path(%rip),%rdi
    mov $(write_end-write_path),%esi
    xor %edx,%edx
    int $0x80
    cmp $3,%rax
    jl fail
    mov %rax,%r12
    mov $7,%eax
    mov %r12,%rdi
    lea buf(%rip),%rsi
    mov $64,%edx
    int $0x80
    cmp $(payload_end-payload),%rax
    jne fail
    lea payload(%rip),%rsi
    lea buf(%rip),%rdi
    mov $(payload_end-payload),%ecx
    cld
    repe cmpsb
    jne fail
    mov $7,%eax
    mov %r12,%rdi
    lea buf(%rip),%rsi
    mov $1,%edx
    int $0x80
    test %rax,%rax
    jne fail
    mov $9,%eax
    mov %r12,%rdi
    int $0x80
    test %rax,%rax
    jne fail
    /* Leave a write handle open; reaper must discard staged changes. */
    mov $6,%eax
    lea discard_path(%rip),%rdi
    mov $(discard_end-discard_path),%esi
    mov $1,%edx
    int $0x80
    cmp $3,%rax
    jl fail
    mov $1,%eax
    lea message(%rip),%rdi
    mov $(message_end-message),%esi
    int $0x80
    mov $43,%edi
    jmp exit
fail:
    mov $44,%edi
exit:
    mov $2,%eax
    int $0x80
    ud2
.section .rodata
read_path: .ascii "/README.TXT"
read_end:
read_value: .ascii "snarOS storage online.\n"
write_path: .ascii "/FDTEST.TXT"
write_end:
discard_path: .ascii "/DISCARD.TXT"
discard_end:
payload: .ascii "fd persistence proof\n"
payload_end:
message: .ascii "Filesystem syscalls OK\n"
message_end:
.section .data
buf: .zero 64
.section .note.GNU-stack,"",@progbits
