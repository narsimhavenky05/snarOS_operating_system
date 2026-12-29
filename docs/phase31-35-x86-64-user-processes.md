# snarOS — Phases 31–35: x86-64 user-space foundation

## Scope and checkpoint

This source overlay starts from the Phase 30 x86-64/UEFI kernel and the
Phase 30 printable-ASCII console correction. The i686 sources remain frozen.
Phase 30 already had UEFI loading, memory management, interrupt-driven
keyboard, framebuffer console, scheduler, synchronization and a kernel shell.
This milestone adds the first *separate executable* running at CPL 3. It is not
a Linux-compatible OS or a general application environment yet.

## Architecture

```text
UEFI loader -> kernel64.elf (relocation-free runtime image)
                     |
                     +-- GDT / TSS / IDT / APIC
                     +-- physical allocator -> kernel paging -> heap
                     +-- IRQ-return scheduler
                     |      +-- kernel tasks (CPL 0, kernel CR3)
                     |      +-- user tasks (CPL 3, separate CR3 per task)
                     +-- embedded user/hello.elf, parsed at launch
                     +-- kernel shell: run hello
                              |
                              v
                      ELF RX/R/RW + private user stack
                              |
                            int 0x80
                              |
                    kernel syscall handler / guarded stack
                              |
                       IRETQ or process termination
```

The chosen first-stage user ABI is intentionally small: one boot CPU,
one thread per process, one 2 MiB virtual arena, up to 64 backed user
pages, static ELF64, fixed virtual base, integer-only tasks and a
kernel-owned system-call console. Do not interpret these design limits
as production-grade application isolation.

## Phase 31 — Ring 3 privilege transition

Previously all tasks ran with kernel CS 0x08 and SS 0x10. A bug in a kernel
task could affect the entire kernel. Add two DPL 3 segments to the GDT:
user data selector 0x2b and 64-bit user code selector 0x33. Existing
TSS descriptor remains at 0x18. On every scheduler selection, TSS.RSP0
is set to the selected task's dedicated supervisor-only stack top.
On kernel-to-user return, the scheduler supplies a synthetic frame:
RIP from the validated ELF entry, user CS/SS, RFLAGS 0x202 (IF=1, IOPL=0),
and RSP in the private user stack. The existing interrupt assembly
restores integer registers and executes IRETQ. An interrupt from CPL 3
uses the TSS.RSP0 kernel stack, so untrusted user memory is not the
kernel's interrupt stack. Frame validation checks the frame itself is
inside the current guarded supervisor stack and checks user selectors.

Only IDT vector 0x80 has DPL 3. All device IRQ and ordinary exception
gates remain DPL 0. TSS I/O bitmap offset lies beyond the descriptor
limit; user I/O is denied. Disable unsupported SYSCALL and SYSENTER
entry mechanisms, FSGSBASE and user RDPMC. Kernel uses integer registers
only; CR0.TS denies unsupported floating-point/SIMD access until an
extended-state policy exists. The dispatcher sanitizes returned user
RFLAGS and rejects noncanonical saved instruction/stack pointers. The
kernel has no general debugger, signal or TLS state yet.

Sources: cpu64.h, cpu64_vectors.h, cpu64.c, task64.c.
Verification: the normal embedded executable must issue real int 0x80 calls
with CPL 3 selectors, return through IRETQ, and eventually exit 42.
Kernel-mode breakpoint/IST tests and fatal tests remain unchanged.

## Phase 32 — Process-private address spaces

A different process must not be able to read other processes or kernel
memory merely by using the same virtual address. Each process owns
four PMM frames (PML4, PDPT, PD, PT) and its own data/code/stack frames.
Kernel PML4 entries are shared supervisor-only mappings across roots.
A reserved PML4 slot 1 is dedicated to the user arena; it must be absent
from the kernel root. The user hierarchy has U/S=1 at every level, while
kernel root entries never set U/S. User leaf permissions:

| Region | Virtual range / rule | Permissions |
|---|---|---|
| Null guard within arena | 0x8000000000 | unmapped |
| ELF code | begins 0x8000001000 | user RX |
| ELF read-only data | page-aligned | user R, NX |
| ELF data + BSS | page-aligned | user RW, NX |
| Stack guard | 0x80001fb000 | unmapped |
| User stack | 0x80001fc000 to 0x8000200000 exclusive | user RW, NX |
| Dedicated interrupt stack | high kernel arena, guard below | supervisor RW, NX |
| Kernel code/data/MMIO/direct map | existing kernel mappings | supervisor only |

Page-table frames and user content are zeroed through the existing
supervisor identity map. The ELF loader copies data via physical aliases,
not by writing to a user pointer. Scheduler refreshes shared supervisor
PML4 entries before selecting a process CR3; both old and new supervisor
stacks stay mapped during the switch. No global pages or PCID, so CR3
reload invalidates old translations on this CPU. Kernel mapping mutation
is forbidden with a user root active. Destroy only inactive process roots
after returning to the kernel root.

Sources: user64_memory.c, user64.h, vmm64_boot.c, task64.c.
Verification: two concurrent launches have distinct roots and distinct
physical frames at identical virtual addresses; both observe their own
initialized data and zero BSS and may mutate them independently.
Boot tests require the real CPU page-fault codes for supervisor read,
writing RX text, executing NX stack and reading the omitted guard.

## Phase 33 — Custom system call ABI

User applications cannot directly call arbitrary kernel functions.
The first ABI uses an interrupt gate rather than the fast SYSCALL
instruction (which needs a separate stack/entry contract). RAX is the
syscall number and return value; RDI/RSI carry arguments. Other saved GPRs
are preserved. No user-pointer dereference in the kernel: copy_from
validates the entire bounded span in the current address space before
copying into a kernel buffer. Console output uses printable ASCII or
newline, replacing other bytes with '?'. Syscalls run with IF=0;
write accepts no more than 256 bytes per call.

| Number | API | Parameters | Result |
|---|---|---|---|
| 1 | write | RDI buffer, RSI length | bytes, -14 bad pointer, -22 length |
| 2 | exit | RDI status (low 8 bits) | never returns |
| 3 | yield | none | 0, another task can run |
| 4 | getpid | none | current task slot |
| 5 | ticks | none | timer tick counter |
| other | unsupported | — | -38 |

These are snarOS-specific numbers, not POSIX/Linux. No file descriptors,
dynamic allocation syscall or user-space standard library in this phase.
Source: user64.c. The embedded program verifies getpid, invalid pointers
(including a kernel code address at boot), oversized write, unknown
syscall, yield, timer ticks and console output.

## Phase 34 — ELF64 executable loading

Build user/hello.S into *its own* immutable ELF64 with user/linker.ld.
The build embeds the exact resulting bytes into kernel read-only data
via user_embed.S. The loader parses the ELF header and at most eight
program headers, accepts only little-endian ET_EXEC for x86-64, checks
all offsets, memory lengths, page alignment, disjoint segment page
ranges, W^X policy, entry point inside executable file-backed bytes,
guard/stack collision and page budget. It rejects dynamic, interpreter,
TLS and unsupported header types. It allocates pages, copies file bytes,
leaves BSS zero, and maps a separate zeroed NX stack. Allocation failure
rolls back all owned frames, without publishing a runnable task.

Sources: user64_elf.c, user64_memory.c, user/hello.S, user/linker.ld,
kernel/user_embed.S, target.mk. A separate user ELF is necessary to
establish the program/kernel boundary; embedding it is merely a transport
until a real filesystem and executable loader are available.

## Phase 35 — Process lifecycle and exception containment

Kernel tasks and user processes integrate with the existing scheduler.
Creation allocates a guarded kernel stack, private page tables and
user mappings before publishing READY. READY -> RUNNING -> READY via
timer preemption or voluntary yield. Exit/fault/deadline set DONE with
a result kind, status/vector, error code. The waiting kernel shell or boot
test reaps a DONE process after it is no longer current, frees all of its
owned frames and supervisor stack, and clears the slot. Other kernel tasks
and keyboard IRQs continue running. Fatal kernel exceptions still use
the existing panic diagnostics; NMI, double fault and machine check are
not treated as recoverable user faults. The initial process budget is
200 timer interrupts received while running; this is a CPU-time budget,
not wall-clock accounting for general applications. The built-in shell
waits synchronously on the demo process.

Boot self-tests require two normal processes to exit 42, and six
negative modes:

| Mode | Expected outcome |
|---|---|
| Read supervisor kernel code | #PF, error 0x5 |
| Write read-only user text | #PF, error 0x7 |
| Execute NX stack | #PF, error 0x15 |
| Execute port I/O | #GP, error 0 |
| Infinite integer loop | budget expiration and reaping |
| Read unmapped user guard | #PF, error 0x4 |

The PMM free and allocated counters must match the pre-test baseline.
Any failed predicate prevents the new boot success markers and reports
failure. The QEMU runner now requires all five new markers, preserves
the old regression markers and injects real PS/2 keys for 'run hello',
requiring the newly emitted message and exit status rather than
accepting output from the earlier boot test.

## Operating procedure

```bash
make rebuild
make audit host-test
make regression
make run
```

At the snarOS prompt:

```text
snarOS> help
snarOS> run hello
Hello from Ring 3 snarOS!
Process exit: 42
snarOS> version
snarOS x86-64 UEFI - phase 35
```

The above display is the intended acceptance output, not a recording
of a QEMU run in the package-building environment.

## Verification performed when preparing this overlay

- Strict freestanding x86-64 ELF and PE/COFF compilation/link: passed.
- Phase 18–30 binary audits and hosted tests: passed.
- Phase 31–35 separate ELF layout/embedding and interrupt instruction audit: passed.
- Hosted tests on actual user ELF: malformed headers, overlap, W^X, bounds,
  BSS zero, two independent frame sets, stack guard, copy bounds, and failure
  injection at every allocation step: passed.
- Boot log parser rejects missing new evidence: passed.
- Four controlled prior CPU/page-fault variant binaries build and audit:
  tested without executing their privileged instructions.

QEMU, OVMF and FAT/GPT utilities are unavailable in the package-building
environment. Real privilege transitions, fault codes, timer termination,
QMP keyboard test and runtime frame counts must still be verified under
WSL/QEMU and GitHub Actions before Phase 35 is declared complete.

## Remaining work and limitations

This is the first controlled Ring 3 prototype, not a general process
subsystem. Only the embedded test ELF is exposed. No disk filesystem,
arbitrary exec, argv/envp, users, credentials, permissions, signals,
file descriptors, shared libraries, IPC, fork, SMP, FPU/SIMD context
management, ASLR, demand paging or hardened syscall/exception fuzzing.
The kernel shares its supervisor mappings across address spaces; this
does not claim mitigation of speculative-execution attacks. No hostile
third-party app execution or physical-hardware validation is claimed.
Future work: persistent storage and filesystem drivers, VFS, file
descriptor syscalls, disk-backed program loading and a genuine user shell.
