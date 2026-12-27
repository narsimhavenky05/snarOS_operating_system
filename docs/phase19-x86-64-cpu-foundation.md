# snarOS — Phase 19: x86-64 CPU foundation

**Scope:** the active x86-64 UEFI target only.  
**Prerequisite:** Phase 18 UEFI boot and migration to a single active x86-64 CI job.  
**Status:** implementation, strict compilation, hosted tests and binary audits completed in the preparation workspace. QEMU/OVMF execution must be verified on the developer's machine/CI before declaring this phase complete.

## 1. Why this phase exists

Phase 18 demonstrated that a UEFI application can load a relocation-free ELF64
kernel, exit UEFI boot services and hand it a validated memory map and framebuffer.
It inherited the processor's existing descriptor tables and page tables. Its green
stripe was boot evidence, not a graphical shell. Before allocating memory, enabling
interrupts or running tasks in the new 64-bit kernel, snarOS needs control of
exception delivery. The old 32-bit kernel is a historical learning implementation:
its PIC/PIT, paging, heap and scheduler do not automatically become x86-64 services.

This phase installs our own CPU descriptor tables and verifies both paths through
the interrupt machinery: a deliberately recoverable event and a terminal fault.
No external interrupts are enabled.

## 2. Deliverables and acceptance

| Component | Implementation | Acceptance |
|---|---|---|
| CPUID | Vendor, required MSR/PAE/LM feature validation | CPU FEATURES OK |
| GDT | Null, ring-0 long-mode code, ring-0 data, 16-byte TSS descriptor | GDTR, CS, SS and TSS busy state read back |
| TSS | 104-byte packed long-mode task-state segment; RSP0 and four IST stacks | TR selector read back, IST probe |
| IDT | All 256 entries populated with 16-byte interrupt gates | IDTR and gate address/flags verification |
| ISR generation | 256 assembly stubs + signed relative offsets | Actual linked opcode audit |
| Frame | 15 saved integer registers; normalized vector/error; hardware return state | INT3 register, DF and stack probe |
| IST | Dedicated stacks for double fault, NMI, machine check and test vector | INT 0xF1 executes on designated stack and returns |
| Panic | Serial vector, error, RIP/RSP, CS/SS, RFLAGS, full GPR frame, CR2 for #PF | Dedicated isolated fault images |
| Regression | Original Phase 18 tests + hosted descriptors + opcode audit + five UEFI boots | PHASE 19 CPU REGRESSION PASS |
| CI | One x86-64 UEFI job; fault logs retained | Green GitHub Actions job |

The artificial fault variants are normal development tests, not user-facing kernel
features. They deliberately stop the virtual machine kernel and are not included
as the default boot selection.

## 3. Boot architecture

```text
UEFI firmware (OVMF)
  -> BOOTX64.EFI
     -> ELF64 validation and allocation
     -> boot ABI, framebuffer and raw UEFI memory map
     -> ExitBootServices
     -> handoff64 (CLI, CLD, kernel stack)
  -> kernel64_entry -> kernel64_main
     -> Phase 18 boot information checks
     -> CPUID validation
     -> build GDT, TSS, IDT and IST stacks
     -> LGDT, reload CS/data selectors, LTR, LIDT
     -> verify registers and descriptor tables
     -> INT3 / register preservation test
     -> INT 0xF1 / alternate-stack test
     -> normal image: draw Phase 18 stripe and halt
     -> fault image: trigger selected exception and diagnose/halt
```

All kernel addresses remain runtime-base-relative. The ELF image is linked as
offsets from zero; ISR offsets are signed 32-bit distances from their table.
Runtime code computes actual 64-bit handler addresses after the loader places
the image. There are no new runtime ELF relocations. The Phase 18 PE32+ firmware
loader and its DIR64 relocation remain unchanged.

## 4. Source layout

| File | Responsibility |
|---|---|
| arch/x86_64/include/cpu64_vectors.h | Selector constants, IST test vector and hardware error-code vector list shared with assembly |
| arch/x86_64/include/cpu64.h | Packed descriptor layouts, interrupt frame and public CPU interfaces |
| arch/x86_64/cpu/descriptors.c | Pure descriptor encoding/address helpers, canonical-address and overflow-safe bounds logic |
| arch/x86_64/cpu/cpu64.c | CPUID checks, bootstrap CPU table construction, initialization/readback, dispatcher and panic |
| arch/x86_64/cpu/tables.S | Privileged table/segment register installation |
| arch/x86_64/cpu/isr.S | All 256 vector stubs, common save/restore and IRETQ |
| arch/x86_64/cpu/probes.S | Recoverable INT3/IST tests and controlled fatal exceptions |
| arch/x86_64/kernel/kernel64.c | Wires CPU initialization into validated boot path |
| arch/x86_64/target.mk | Build sources, fault variants, audits and regression |
| scripts/phase19-audit.py | Inspect actual linked ISR machine instructions and relative targets |
| scripts/phase19-host-test.sh | Compile and execute pure C and log-parser tests |
| tests/phase19/test_cpu64.c | Encoding and bounds assertions |
| tests/phase19/test_runner.py | Negative tests for diagnostic log acceptance |
| scripts/phase18-qemu.py | Extended normal marker/fault checks and temporary local emulator I/O |
| .github/workflows/snaros-regression.yml | Only x86-64 active; retains per-variant evidence |

The existing BIOS/i686 source paths are not edited. There is no second active CI
job. Historic phase files and commit history remain available.

## 5. CPU feature detection

CPUID leaf 0 provides the maximum basic leaf and vendor string (EBX, EDX, ECX).
Leaf 1 EDX supplies MSR and PAE support. Extended leaf 0x80000001 EDX supplies
long-mode support, checked only after confirming that the extended leaf is available.
Raw feature values are printed in serial diagnostics. We do not pretend that all
features returned by CPUID are enabled or used. LA57 and CET are not supported by
this bootstrap handoff; the code refuses those already-enabled states. The current
stack must be within the Phase 18 reserved stack, IF and DF clear, and all descriptor
storage within the allocated kernel image. These checks prevent silently proceeding
with an incompatible environment.

## 6. Global Descriptor Table

In long mode, ordinary code/data segmentation is largely flat; selectors still
matter for code mode, access rights and system descriptors. Our GDT contains five
8-byte words (40 bytes):

| Selector | Contents |
|---|---|
| 0x00 | Null descriptor |
| 0x08 | Present ring-0 executable/readable long-mode code; L=1, D=0 |
| 0x10 | Present ring-0 readable/writable data |
| 0x18 | Available 64-bit TSS descriptor, low word |
| 0x20 | TSS descriptor high word (not a separate selector) |

The code/data accessed bit is initialized so the processor need not set it. A
64-bit TSS descriptor occupies two adjacent slots, with the full TSS address split
across its base fields. Its limit is sizeof(TSS)-1 = 103. LGDT only changes the
GDTR; it does not reload the cached segment descriptors. Assembly uses a far return
to reload CS; it then changes DS/ES/SS and clears FS/GS selectors. LTR loads the
task register and marks the TSS descriptor busy. SGDT, SIDT, STR, CS and SS are
checked after installation, including the expected 0x89 to 0x8B descriptor change.

## 7. Task State Segment and IST

The long-mode TSS is not the old hardware-task-switching model. It contains
privilege-level stack pointers, seven possible interrupt stack pointers and an
I/O-permission map offset. RSP0 is the reserved bootstrap stack top (future ring-3
entry will need per-task kernel-stack management). The I/O map base is 104,
outside the TSS's limit, so no I/O-permission bitmap is installed. All storage is
zero-initialized by the existing ELF BSS loader.

| IST index | Purpose |
|---|---|
| 1 | #DF double fault (vector 8) |
| 2 | NMI (vector 2) |
| 3 | #MC machine check (vector 18) |
| 4 | Controlled software vector 0xF1 |
| 5–7 | Unused |

Each configured stack reserves 16 KiB and starts at a 4 KiB-aligned base. The TSS
stores its top because x86 stacks grow downward. The IDT gate's nonzero IST field
directs the CPU to that stack even at the same privilege level. The 0xF1 probe
checks that the actual saved frame is inside IST4 and that interrupted RSP is in
the original stack. IRETQ must restore the old execution context. These are
separate emergency/test stacks, not guard-paged stacks; page protection and
per-CPU IST allocation are future work. Actual NMI/#MC/#DF injection is not tested.

## 8. Interrupt Descriptor Table and assembly frame

The IDT contains 256 descriptors, each 16 bytes; the limit is 4095. Each interrupt
gate contains offset low/mid/high, selector 0x08, IST field, attributes 0x8E
(present, DPL0, interrupt gate), and zero reserved fields. No user-mode entry
gate is exposed. A 10-byte packed IDTR operand supplies its 64-bit base and limit.

The CPU pushes RIP, CS, RFLAGS, original RSP and SS in the long-mode interrupt
frame; exceptions with hardware error codes add another 8-byte slot. For vectors
8, 10–14, 17, 21, 29, 30, the stub assumes a hardware error code; other vectors
push a synthetic zero. The list covers current defined error-code exception
vectors, including optional CPU features. Never software-INT an error-code
exception vector with this stub: software INT does not synthesize that error word.
All stubs push their vector number and branch to one common handler.

```text
low address / RSP at C frame pointer
  r15 r14 r13 r12 r11 r10 r9 r8
  rdi rsi rbp rbx rdx rcx rax       (15 x 8)
  vector error                      (2 x 8)
  rip cs rflags rsp ss              (5 x 8)
high address
Total = 176 bytes
```

The common stub preserves all 15 non-RSP GPRs; original RSP is in the hardware
frame. CLD normalizes DF before C, RBX retains the frame pointer across the SysV
call, and RSP is rounded down to a 16-byte call alignment without losing the
original frame. Registers are popped in reverse order, vector/error are dropped
and IRETQ restores the interrupted state. The build uses -mno-red-zone and
-mgeneral-regs-only; interrupt handlers do not use SIMD/FPU state, which this
phase does not save. Static assertions lock C layout to assembly byte offsets.
The binary audit decodes actual PUSH/JMP instructions for each vector and confirms
they converge on the shared integer-save/restore/IRETQ sequence.

## 9. Recoverable tests and panic design

The INT3 test loads 15 distinct 64-bit register patterns, places a stack sentinel
and deliberately sets DF. The dispatcher recovers only when the probe is armed,
the vector is exactly 3, the return RIP matches the designated label, the saved
stack is valid, selectors/flags match, and live C flags show DF and IF clear.
After returning, assembly checks all register values, the sentinel, and restored
DF; it then clears DF before returning to C.

The IST test has a separate arm value and expects vector 0xF1, its own exact
return label and frame location on IST4. Both probes must finish before the
normal success marker is allowed. Other exceptions report a panic, never skip
the instruction blindly. Panic disables maskable interrupts, avoids allocation
and locks, prints the register snapshot through bounded serial polling and
halts. A simple recursion guard halts on nested panic. CR2 is logged for vector
14, but a real page fault will be tested in the subsequent paging phase.

| CPU_TEST | Injected event | Required vector | Required error code |
|---|---|---|---|
| 0 (default) | No fatal exception | — | — |
| 1 | UD2 invalid opcode | 6 | synthetic 0 |
| 2 | DIV by zero | 0 | synthetic 0 |
| 3 | Load DS with selector 0x38 beyond GDT | 13 | 0x38 |

Expected fatal tests must show the matching exception, valid nonzero RIP/RSP/frame,
and HALTED marker without a success marker. A hang alone is not a pass. The parser
also tests rejection of wrong/incomplete logs. Fault images build in separate
directories and a CPU_TEST stamp forces kernel64.o to rebuild when switching
variants in the same directory.

## 10. Installation and verification

Run in the real WSL project root, not Git Bash:

```bash
cd /mnt/c/Projects/snarOS
git status --short
git log -1 --oneline
git tag --list phase-18
# Only if absent and HEAD is the verified Phase 18 cutover:
# git tag -a phase-18 -m "Phase 18: x86-64 UEFI foundation"
bash "/mnt/c/Users/pc/Downloads/snarOS-Phase-19-apply.sh" --check
bash "/mnt/c/Users/pc/Downloads/snarOS-Phase-19-apply.sh"
make rebuild && make info
make regression
make run
```

Preflight checks tracked/untracked core modifications, the reference hashes of
active x86-64 source/build paths and ancestry of the phase-18 checkpoint if
present. It will not overwrite divergent sources or untracked destinations. It
backs up replaced files under the user's home and restores touched files if
installation is interrupted. The ZIP is a human-reviewable source overlay, not
a complete project or a prebuilt OS; use the installer for normal integration.

Regression includes the prior ELF64/PE32+ binary audit and host loader tests,
new host tests and ISR audit, normal OVMF boots at 128M and 512M (memory-map
growth check), and controlled fault boots at 128M. Normal and fault tests are
staged in separate build directories. QEMU I/O uses local temporary paths and
serial/QEMU logs are copied back on exit. The prior WSL slow-copy correction in
phase18-image.sh and i686 timeout diagnostic script are preserved. OVMF images
and temporary vars are not shared mutable firmware state.

Normal output expected (not a transcript from this workspace):
```text
PHASE 18 BINARY AUDIT PASS ...
PHASE 19 ISR AUDIT PASS ...
PHASE 18 HOST TEST PASS
PHASE 19 HOST CPU TEST PASS
PASS: OVMF boot 128M ...
PASS: OVMF boot 512M ...
PHASE 18 UEFI REGRESSION PASS
PHASE 19 NORMAL CPU BOOT PASS
PASS: fatal variant 1; vector 6, error 0x0, diagnostic halt
PASS: fatal variant 2; vector 0, error 0x0, diagnostic halt
PASS: fatal variant 3; vector 13, error 0x38, diagnostic halt
PHASE 19 CPU REGRESSION PASS
```

Normal QEMU still displays the green stripe. The console is not interactive yet.
After closing QEMU, examine build/x86_64/serial-256M.log (or selected RAM).
A failed run should retain build/x86_64/serial-*.log, qemu-*.log, and analogous
logs under phase19-fault-1, -2 and -3. Inspect the first missing or failing marker
rather than increasing timeout or declaring a pass without evidence.

After local tests pass:
```bash
git add arch/x86_64/ scripts/phase18-qemu.py scripts/phase19-* tests/phase19/ docs/phase19-x86-64-cpu-foundation.md .github/workflows/snaros-regression.yml
git commit -m "feat: implement x86-64 GDT, TSS, IDT and exception diagnostics"
```
Push using the previously working Windows Git Bash credential manager:
```bash
cd /c/Projects/snarOS
git -c credential.helper= -c credential.helper=manager push origin main
```
Wait for the x86-64 job to turn green before marking phase complete and tagging:
```bash
git tag -a phase-19 -m "Phase 19: x86-64 CPU foundation"
git -c credential.helper= -c credential.helper=manager push origin phase-19
```

## 11. Verification actually performed in preparation

- Strict GCC/binutils normal ELF64 and PE32+ build: PASS.
- Phase 18 binary audits, including real embedded ELF and PE DIR64: PASS.
- Phase 18 hosted ELF loader/UEFI exit/boot ABI tests: PASS.
- Phase 19 hosted TSS/IDT layout, vector classification, canonical addresses,
  overflow-safe bounds and fatal log parser rejection tests: PASS.
- Actual linked 256-stub opcode/frame audit in every variant: PASS.
- Fault variants 1, 2, 3 separate strict binaries: PASS.
- QEMU, OVMF and GPT/FAT tools were not installed in this preparation environment;
  actual boot tests and disk image construction were not performed here. The
  developer's existing Phase 18 WSL toolchain and CI must execute those gates.

## 12. Limitations and next layers

This remains a single bootstrap CPU, kernel-only prototype. IF stays clear.
The firmware page tables are inherited: descriptor/stack storage is loader
reserved, but kernel-controlled W^X, guard pages, NX and page ownership are not
yet enforced. ELF segment flags describe layout, not actual CPU permissions.
There is a small descriptor handover interval in which asynchronous NMI/MCE could
race; truly robust handover needs its own more comprehensive emergency plan.
No IRQ routing, APIC initialization, SMP, FPU context, userspace, syscalls,
scheduler, keyboard, allocator, filesystem or production hardening is claimed
for the active x86-64 target by this phase.

Proposed next layer is **Phase 20 — x86-64 physical memory management**:
normalize the UEFI map, reserve boot/kernel/stack/framebuffer and firmware
regions, track 4 KiB physical frames with checked ownership and tests. Then
kernel-owned page tables and page faults, followed by interrupt controller/timer
and the 64-bit migration of higher-level kernel services. These are proposed
milestones, not completed functionality.

## Technical references

- Intel 64 and IA-32 Architectures Software Developer's Manual, Volume 3A
  (protected-mode management and interrupts/exceptions, including 64-bit gates,
  stack frames and IST): https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html
- Intel SDM Volume 2 (LGDT, LIDT, LTR, CPUID, IRET/IRETQ instruction descriptions).
- AMD64 Architecture Programmer's Manual Volume 2: System Programming,
  publication 24593: https://www.amd.com/en/search/documentation/hub.html
- System V AMD64 ABI calling convention: https://gitlab.com/x86-psABIs/x86-64-ABI

## 13. First QEMU regression failure — recovery label relocation

The first developer OVMF run successfully entered 64-bit mode, validated CPUID,
loaded our GDT/TSS/IDT, and delivered the deliberately generated INT3.
The serial snapshot showed vector 3, zero error, CS=8, SS=0x10, saved DF=1
and the expected fifteen integer register patterns. However the recovery
dispatcher rejected the frame and correctly took the fatal panic path.

Root cause: the ELF is linked at virtual address zero as an offset-based
image, and the UEFI loader copies it to a nonzero runtime base. GCC emitted
R_X86_64_REX_GOTPCRELX for the two external resume labels; GNU ld relaxed those
loads to MOV with absolute link-time offsets. It left no outstanding relocation
records. The comparison against the CPU's full runtime RIP consequently failed
even though the interrupted frame was valid. The previous binary audit did not
inspect these address materialization instructions.

Fix: both expected return addresses are explicitly generated with
LEAQ label(%rip),register. The existing recovery conditions are unchanged.
The linked-binary audit now requires an actual RIP-relative LEA for both resume
labels inside cpu64_dispatch. In particular, the IST probe suffers from the same
underlying bug and is fixed together with INT3. This is a position-independence
correction, not a relaxation of the validation checks.

Verification: the new audit must reject the original uncorrected linked binary;
strict rebuild, hosted tests and linked-binary audits must pass on the corrected
normal and fatal-test variants. Actual OVMF execution remains the developer's
acceptance gate.
