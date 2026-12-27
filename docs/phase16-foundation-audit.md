# snarOS — Phase 16: Kernel foundation audit and regression automation

Baseline: Phase 15, commit `30260b9`, user-confirmed WSL build and QEMU run. This phase deliberately remains BIOS, i686 protected mode, single CPU and ring 0. It supersedes the old Phase 15 document's proposal to introduce ring 3 in Phase 16. We first establish repeatable evidence for the existing kernel before migration.

## Architecture and scope

The Phase 15 reference kernel provides boot/E820, interrupt handling, PMM, VMM, heap, scheduler, synchronization, PS/2 and VGA editor. Phase 16 does not replace those implementations. It adds a polled diagnostic UART (COM1), ordered boot checkpoints and panic evidence, aggregate scheduler/input progress counters, a read-only source inventory, strict build checks, hosted regression tests and QEMU acceptance automation. The normal VGA UI remains unchanged. The boot checkpoint follows the real code and is not a fabricated success message: a failing self-test panics before subsequent checkpoints. The READY marker means initialization and all boot self-tests returned successfully; continuing worker/input behavior is separately checked.

The diagnostic channel is initialized before IDT setup. UART polling has a fixed bound and disables logging if transmission cannot proceed. Logging never prints individual keys or editor contents. When the kernel panics, its existing VGA output is mirrored to serial, including exception vector, error code, registers and CR2 for page faults. A last HALTED marker follows the diagnostics and precedes the existing permanent CPU halt. No logs are automatically uploaded from a local run. The CI job retains its own generated test results. Serial I/O is still legacy x86 hardware-dependent; Phase 17 must abstract it. It is not a general multi-writer, interrupt-safe or SMP logging subsystem. Its root-side reporting adds measurable instrumentation overhead; do not benchmark it as an optimized product.

## Source review findings and next-phase obligations

Review is based on reconstructed Phase 15 source, not a direct checkout of the user's live filesystem. Installer preflight requires the actual checkpoint and clean core source; the local source audit records exact file hashes and candidate line numbers. Candidate lists are a navigation aid, not proof of comprehensive correctness. The following are documented design constraints rather than newly demonstrated defects.

| Component / relevant source | Present behavior and limitation | Next action |
|---|---|---|
| boot/boot.s, boot/stage2.s, boot/layout.inc, kernel/entry.asm | BIOS EDD, E820, A20, GDT, 16/32-bit transition, reserved low RAM addresses; load window 0x10000–0x80000; stack at 0x90000. | Phase 17 boot contract and Phase 18–19 UEFI; preserve BIOS reference and source-to-binary checks. |
| linker.ld | Entry 0x10000; RX and RW segments; linker asserts file and BSS bounds. ELF GNU_STACK metadata is non-executable but does not itself enforce NX in non-PAE i686. | Separate target linker scripts, explicit higher-half/physical-map policy; Phase 20 NX and page permissions subject to CPU support. |
| kernel/pmm.c, pmm.h | E820 uses 64-bit base/length, clips to 4 GiB; 32-bit physical addresses, fixed million-frame bitmaps, first 1 MiB reserved. Range clipping before addition and frame ownership checked; no >4 GiB support. | Phase 17 distinct address and size types with overflow checks, then Phase 20 scalable frame allocator. |
| kernel/vmm.c, vmm.h | 1024-entry 32-bit page tables, 4 KiB pages, CR0/3/4 and INVLPG, direct pointer-to-physical conversion valid only for current identity-mapped tables; fixed virtual arenas. | Interface separation, 64-bit tables and address translation, ownership/direct-map redesign. |
| kernel/heap.c | Integer alignment and size arithmetic, fixed 16 MiB heap arena, preemption exclusion; failure-rollback logic and stress tests. | Review every allocation-size contract and metadata width when porting, retain overflow and exhaustion tests; SMP locking deferred to Phase 39. |
| kernel/task.c, context.s, isr.asm, interrupts.h/c | 32-bit saved register frame, fixed selectors, stack guards, alignment, ring-0-only IRETD; no saved FPU/SIMD state (kernel compile flags disable them). | Phase 17 architecture frame/CPU APIs; Phase 21 64-bit context and actual target tests; Phase 25–28 user context/TSS/syscall changes, XSAVE policy before allowing relevant instructions. |
| kernel/task.c, memory_lock.h, sync.c | Interrupt masking and preemption exclusion are local-CPU mechanisms; wait queues hold task IDs, finite timeouts use modular 32-bit ticks, objects must outlive waiters; no universal deadlock freedom. | Phase 17 abstractions, preserve foreground/IRQ contracts, introduce atomics/memory ordering and audited SMP locks in Phase 37–40. |
| kernel/timer.c, pic.c, keyboard.c, io.h | PIT 100 Hz approximate delivered ticks and wrap; PIC legacy routing; PS/2 assumes controller available; port I/O embedded in drivers. | Abstract clock and IRQ routing; initial 64-bit parity must use a verified transitional timer/IRQ path or explicitly move forward minimal APIC pieces. ACPI/APIC and calibrated timers in Phase 22–24. Hardware discovery and driver fallback needed. |
| kernel/terminal.c, input.c | VGA 80x25 text memory, legacy cursor ports, a single foreground editor. | Separate console contract and framebuffer port; GOP is not accelerated graphics. |
| kernel/serial.c | Fixed COM1 port, bounded polling, root/panic writer. | Architecture/device separation; general event logging and resource accounting in Phase 32–33. |
| Entire kernel | No hostile user process isolation, user-mode syscalls, DMA protection, SMP, formal verification or real-hardware compatibility evidence. | No production/security guarantees; use staged target acceptance and fault containment design. |

Safety boundaries: current tests exercise trusted ring-0 code and emulated legacy hardware only. Do not infer complete security from ELF permissions or stack guards. An unmapped guard catches a tested access, not all stack overflows; a sufficiently large jump over it may still corrupt other memory. No user/kernel isolation yet. The fixed heap and task count are intentionally small. Current machine-level register and pointer operations are architecture-dependent; merely globally replacing `unsigned int` with a 64-bit type would break fixed-width hardware and file layouts.

## Implementation and evidence

- `kernel/serial.c/h`: COM1 initialization, bounded TX, CRLF and decimal output.
- `kernel/kernel.c`: boot checkpoints after IDT, PMM, VMM, heap, task, PIC/PIT/PS2 configuration, runtime scheduler and sync self-tests; READY then 1-second aggregate health lines. Counters are snapshots, not transactional usage records. Report includes tick, both demo workers, switches, preemptions, IRQ1 and number of consumed input events (no raw input content).
- `kernel/interrupts.c`: preserve VGA panic, add serial marker/error/report/terminator. A crash before UART or IDT initialization can still be silent; test harness times out and fails.
- `Makefile`: optional STRICT=1 treats C warnings as errors, interactive `run` retains serial log, audit / host-test / regression targets. The regression script builds separate fresh directories for each EXCEPTION_TEST. Do not switch build options in an existing output folder without rebuilding.
- `scripts/phase16-audit.py`: 512-byte boot sector and 0x55AA signature, stage 2 exactly 2048 bytes, exact image composition and zero padding, ELF32 little endian i386 executable entry, LOAD ranges, permission separation, no dynamic loader, non-executable stack metadata, per-file SHA-256.
- `scripts/phase16-source-audit.py`: line-numbered inventory of hardcoded address/width/CPU/ownership candidates; manually review before Phase 17.
- `tests/phase16/`: retained previous hosted VMM, heap, scheduler, synchronization, PMM, device/editor regressions and new UART mock test. Fixed low-address mappings and host ucontext are required; Linux x86-64 WSL/CI is the intended test host. Hosted tests do not simulate successful hardware IRET execution.
- `scripts/phase16-qemu.py`: QEMU TCG, one vCPU, temporary QMP socket, BIOS raw image snapshot (no physical disk), serial log, bounded timeout, QMP key injection. It checks ordered checkpoints and live counters, then IRQ1 and consumed input count rise after injection. It does not verify all editor keys; prior hosted and manual editor tests remain relevant.
- `scripts/phase16-regression.sh`: runs hosted tests, seven strict builds and image audits, second identical normal build, compares all binaries under same toolchain, three normal QEMU memory sizes and six expected exceptions. Any failed command exits nonzero; logs retained under build/phase16-report. Host time to READY is a diagnostic baseline, not real hardware boot performance.
- `.github/workflows/snaros-regression.yml`: CI on push/PR/manual dispatch, least-privilege contents-read token, native Linux GCC -m32 and GNU binutils lane with real NASM/QEMU. Local WSL lane defaults to user's i686-elf cross compiler; these lanes are not claimed byte-identical. CI uses Ubuntu 24.04 and versioned GitHub actions; future infrastructure versions should be audited/pinned before release/supply-chain claims. No secrets or paid APIs required by build; hosted runner limits depend on account/repository settings.

## Local instructions and acceptance

From committed Phase 15 in WSL, preflight then install package. No old core files are removed. Installer refuses collisions or edits to reference core and backs up modified files to home. The historical untracked detailed project phases/ folder is not touched.

```bash
git tag -a phase-15 -m "Phase 15 verified i686 synchronization baseline" 30260b9
bash "/mnt/c/Users/pc/Downloads/snarOS-Phase-16-apply.sh" --check
bash "/mnt/c/Users/pc/Downloads/snarOS-Phase-16-apply.sh"
make rebuild && make info
make audit
make host-test
make regression
```

Do not create tag twice; if already present, inspect its target with git rev-parse phase-15^{}. Required tools: existing i686-elf GCC, GNU as/ld/objcopy, NASM, QEMU, host gcc, Python 3, Bash, Git, timeout and coreutils. On Windows-backed WSL timestamps can drift; if repeated clock-skew warnings, rebuild from a clean directory and check system clock rather than ignoring them. Never use real disks in regression.

Expected normal matrix: three PASS results for 64M/128M/512M; boot markers in order; both workers plus IRQ0 ticks and scheduler switches increase; QMP injects 'a' and IRQ1 and consumed event counter increase. Live=3. Expected fault matrix:
| case | exception | vector | error | CR2 |
|---|---|---|---|---|
| 1 | #UD | 6 | 0 | n/a |
| 2 | #DE | 0 | 0 | n/a |
| 3 | #GP invalid selector | 13 | 0x18 | n/a |
| 4 | #PF null not present | 14 | 0 | 0 |
| 5 | #PF writing read-only | 14 | 3 | 0x40000000 |
| 6 | #PF guard write | 14 | 2 | 0x42C00000 |

All deliberate faults must emit PANIC and HALTED, and must not emit READY. A timeout, unexpected panic or missing data is a failure, not a pass. A final PHASE 16 REGRESSION PASS is mandatory. Then make run; verify VGA status SCHED OK/SYNC OK, both workers and full editor behavior. Close QEMU and inspect build/serial.log if needed.

```bash
git add Makefile kernel/kernel.c kernel/interrupts.c kernel/serial.c kernel/serial.h scripts/phase16-* tests/phase16 docs/phase16-foundation-audit.md .github/workflows/snaros-regression.yml
git commit -m "test: establish kernel audit, serial diagnostics and regression CI"
git push origin main
git push origin phase-15
```

Check the GitHub Actions result for the commit. Only after local regression, manual runtime and CI pass, tag phase-16 and push that tag. Document any unresolved failures and do not start Phase 17 while a required gate is red.

## Preparation verification status

The available local preparation environment has native GCC/binutils, but no actual QEMU or NASM. Hosted suite and strict equivalent i386 build variants (existing GAS equivalents for entry/ISR) were tested; the supplied source package contains changes/additions only, not the host assembler substitutes. Real NASM, real i686 cross compiler and live QEMU tests on user machine and GitHub Actions remain unverified here. This release is a testable candidate, not a declaration that Phase 16 is complete. Phase 17 will separate architecture dependencies without changing intended reference behavior. Phase 18–21 begin x86-64/UEFI; do not add ring 3 prematurely.
