# snarOS — Phase 17: Architecture abstraction and i686 reference preservation

**Owner:** Sargam Narsimha Rao.  
**Baseline:** Phase 16 local QEMU regression passed; GitHub Actions green after the assembler environment variable correction. Initial Phase 16 commit `614ac25` is in the baseline ancestry. Use the verified `phase-16` tag (the CI-fix checkpoint, not the earlier failed CI commit).  
**Scope:** refactor the working i686/BIOS kernel; no x86-64 or UEFI runtime yet.

## 1. Why this phase exists

A normal memory allocator should not know which instruction loads CR3 or which register an interrupt returns to. A scheduler should decide WHICH task runs, rather than encode the procedure for constructing an i686 IRETD frame. A clock module should count delivered ticks without directly programming a PIT. However, separating such code must not change what the existing OS does. This phase deliberately retains the reference boot chain, page layout, scheduling algorithm, hardware and tests. It introduces replaceable compile-time target contracts rather than a speculative universal architecture runtime.

```text
                       kernel/
   boot map consumer | PMM | heap | task | sync | timer | editor
              |                 |                  |
       typed memory API    CPU/context API     clock / I/O API
              +-----------------+------------------+
                                |
                 arch/i686/include/arch/*.h
                                |
      i686 paging | IRQ/IDT | PIC | context.s | entry.asm | isr.asm
                                |
                  existing boot/ BIOS stage 1/2
```

Phase 18 will add a separate prototype target. The working i686 BIOS target continues to exist. The current build explicitly rejects `ARCH=x86_64` rather than emitting a falsely labeled image.

## 2. Architecture selections

| File | Responsibility and implementation |
|---|---|
| arch/i686/target.mk | Compiler/assembler/linker flags and QEMU target. Only one build target (i686) is enabled. Native CI can override tooling with the established CROSS_* variables. |
| arch/i686/include/arch/types.h | Explicit `phys_addr_t`, `virt_addr_t`, `arch_ptr_t`, `arch_irq_state_t`, `arch_tick_t`. Physical/virtual addresses are both fixed 32-bit typedefs today; they are not distinct nominal types in C. Host pointers use uintptr_t, including 64-bit hosted test processes. |
| arch/i686/include/arch/cpu.h | Local IRQ save/restore, interrupt enable/disable, stack pointer, scheduling trap, idle and deliberate fault helpers. CP/MEM instructions are no longer in generic scheduler C. |
| arch/i686/include/arch/interrupt.h | Fixed-width saved-frame layout matching NASM assembly; compile-time checks: 52 bytes with vector/error/IP/CS/flags offsets 32/36/40/44/48. |
| arch/i686/include/arch/context.h | Construct and validate initial IRETD contexts. Dummy return slot and alignment kept. The frame fits in bounds before fields are read. The scheduler retains task choice, wait queues and ownership checks. |
| arch/i686/include/arch/memory.h | Target memory layout, 4 KiB pages, reference load/stack/VGA/map addresses and 4 GiB physical limit. Low identity mapping conversion deliberately limited to its former use. |
| arch/i686/include/arch/boot.h + kernel/boot_info.h | BIOS memory map accessor and shared handoff ABI; no C direct physical-map magic address in kernel_main. Exact 24-byte range and 3080-byte map assertions. |
| arch/i686/include/arch/io.h | x86 byte port I/O with existing host mock hooks. kernel/io.h is a small compatibility interface used by PS/2 and UART drivers. |
| arch/i686/include/arch/irq.h | Startup controller/IRQ routing adapter; PIC hardware masks remain in the i686 backend. |
| arch/i686/include/arch/timer.h | PIT programming; the generic timer keeps ticks, deadlines and conversion. 100 Hz remains an approximate delivered-tick clock, not a wall-clock guarantee. |
| arch/i686/include/arch/atomic.h | Lock-free u32 relaxed load/store for the single-writer tick counter. No SMP lock or inter-core memory-ordering guarantee. |
| arch/i686/include/arch/console.h | VGA text memory and hardware cursor access; terminal and editor still assume VGA text geometry. No GOP/accelerated rendering yet. |
| arch/i686/entry.asm, isr.asm, context.s | Move existing architecture assembly byte-for-byte, do not rewrite the user's entry or interrupt return. |
| arch/i686/interrupts.c, pic.c, vmm.c | Selected i686 interrupt/panic, PIC and 32-bit paging backends. The VMM currently retains general/stack/heap policy together with the hardware backend; a finer policy split belongs to Phase 20, not this behavioral refactor. |

The assembly and linker contracts are still legacy BIOS-specific. Existing `boot/boot.s`, `boot/stage2.s`, `boot/layout.inc` and `linker.ld` remain unchanged. The architecture checker compares the important duplicated C / BIOS / linker constants to prevent silent drift. Historical `boot/boot.asm` if retained by the user is not used by the selected build.

## 3. Important implementation decisions

### CPU and IRQ

Previously task.c directly contained `pushfl; popl; cli`, `sti`, `mov esp`, `int 0x30` and `sti; hlt`. Now it calls the selected target's IRQ-state and CPU/context API. `arch_irq_save` retains only the previous IF state and restores that state exactly. This remains a **local single-CPU IRQ exclusion mechanism**, not a mutex across CPUs. The hosted path calls the existing fake IF/trap/stack hooks; it cannot perform privileged instructions.

Boot still starts with IRQs disabled. Context creation retains the 52-byte normalized saved frame + four-byte dummy return address. Interrupts are enabled in runtime task frames and idle exactly as before. The native assembly is unchanged; host tests compare its expected frame representation and existing IRET behavior must be verified by the target QEMU gate.

### Memory and heap

The public PMM frame API uses physical addresses; VMM map/translate API uses virtual addresses and a physical output pointer. The current aliases have identical width because this remains i686. They preserve semantically different interfaces for future migration. Pointer arithmetic uses uintptr_t where native/host pointers matter. The 32-bit paging backend, table layout and TLB instructions physically live in arch/i686. The PMM still clips ranges to 4 GiB and retains the bitmap. VMM has the same 44 MiB general region, 4 MiB stack reservation and 16 MiB heap.

The heap public allocation sizes now accept size_t and reject requests above the existing bounded capacity BEFORE conversion to legacy 32-bit block sizes. Existing block header and tag assertions are unchanged; hosted tests exercise sizes above UINT32_MAX and preservation of existing allocations when resizing fails. Remaining internal metadata/size/address arithmetic is intentionally 32-bit because it has been bounded and verified for the current arena. Phase 20 must review these assumptions individually instead of replacing every unsigned int with uint64_t.

### Boot, timer, interrupt routing and console

The boot map retains the existing BIOS-derived 24-byte entries under a documented common handoff contract (magic, count, ranges). It is still physically supplied by BIOS stage 2 at 0x5000; the architecture accessor makes that assumption local. PMM checks the magic and count, filters valid usable ranges and nonvolatile/reserved ranges. The future UEFI loader must translate descriptors into a validated shared format; do not pass UEFI data directly into the BIOS layout.

`arch_timer_start_periodic` programs the PIT while the generic clock is independent of specific register numbers. 32-bit relaxed loads/stores keep the original modular counter semantics, including wrap. IRQ0 has one writer, and the existing IRQ gate serializes writes; adding CPUs will need a new time/accounting and memory ordering design.

The IRQ adapter initializes PIC and unmasks only IRQ0 and IRQ1, with mask readback. IDT creation, vector/error dispatch, fatal exception diagnostics and VGA panic output remain in the target backend. Our next backend must implement the same contract or provide a verified transitional route. Do not assume PIC/PIT or PS/2 is universally present on UEFI hardware.

### Build and regression compatibility

Object files now have separate `build/kernel/` and `build/arch/i686/` paths. Kernel entry/ISR/context objects are linked first, followed by generic and target C objects. Build output paths boot.bin, stage2.bin, kernel.elf/bin and snarOS.img remain the same. Binary hashes can change across phases; reproducibility is checked between identical builds of the same phase and toolchain. The previous CI correction `CROSS_AS=as` is preserved, not reverted.

`make regression` still runs the existing Phase 16 suite and also invokes the Phase 17 architecture checker and hosted architecture tests. Serial marker names deliberately remain `SNAROS P16 ...` and final `PHASE 16 REGRESSION PASS`: these are the **existing acceptance protocol**, not an inaccurate claim that the current source is Phase 16. Phase 17 adds a separate `PHASE 17 ARCHITECTURE CHECK PASS`. No tests were removed; relocated source includes were updated. CI workflow continues with the previously verified native GCC -m32 / real NASM / QEMU lane.

## 4. Acceptance matrix

| Check | Required evidence |
|---|---|
| Architecture boundary | No legacy backend sources or raw privileged inline assembly in generic kernel; no hardcoded selected physical addresses counted by the checker; BIOS/linker constants match. This heuristic is not a proof of portability. |
| Unsupported target | `make ARCH=x86_64` fails at target selection before building. |
| ABI | Static asserts and hosted frame, IRQ nesting, memory layout and timer-wrap tests. |
| Memory | Existing PMM/VMM/heap tests including overflow/exhaustion, 5000 deterministic heap stress operations, new oversized size_t rejection. |
| Scheduler & sync | Existing fixtures and actual boot self-tests, no change to round robin, wait queues, or ownership. |
| Builds | Seven strict variants, all image/ELF layout audits; same-toolchain normal rebuild byte comparison. |
| Runtime | Three QEMU configurations (64/128/512 MiB), worker/timer progression and consumed input after key injection. Six expected exceptions with correct vector/error/CR2 and no READY. |
| Normal display | QEMU VGA/keyboard/editor behavior feels the same; prior SCHED OK/SYNC OK remain visible. |
| CI | GitHub Actions on the exact new commit green. |

## 5. Install, test and commit on the user's WSL machine

Before installing, make sure the Phase 16 tag points to the green CI checkpoint. Do not create it on an unverified commit or overwrite an existing tag. If the tag does not exist and HEAD is the confirmed green Phase 16 commit:
```bash
git tag -a phase-16 -m "Phase 16 verified kernel audit and regression CI"
```

Installer requires the tag in history and unchanged reference code/build/tests; it checks expected normalized hashes, rejects collisions and backs up files before moving them. It copies your real entry.asm from the tracked Phase 16 tree rather than substituting a reconstructed file. The source ZIP is an overlay/change kit, NOT a standalone bootable OS; use the installer for all relocations, especially entry.asm. The existing details folder and Phase 16 history are not touched.
```bash
bash "/mnt/c/Users/pc/Downloads/snarOS-Phase-17-apply.sh" --check
bash "/mnt/c/Users/pc/Downloads/snarOS-Phase-17-apply.sh"
make rebuild && make info
make arch-check
make regression
make run
```
Expect PHASE 17 ARCHITECTURE CHECK PASS and PHASE 16 REGRESSION PASS (inherited suite). If QEMU/CI fails, retain logs and exact error; do not promote the phase. Then close QEMU and stage only phase-specific paths from WSL:
```bash
git add -A -- Makefile arch/ kernel/ tests/phase16/ tests/phase17/ scripts/phase16-host-tests.sh scripts/phase16-regression.sh scripts/phase16-source-audit.py scripts/phase17-arch-check.py docs/phase17-architecture-abstraction.md
git commit -m "refactor: isolate i686 architecture backend and typed kernel interfaces"
```

Push from Windows Git Bash (the user's successful Credential Manager route):
```bash
cd /c/Projects/snarOS
git -c credential.helper= -c credential.helper=manager push origin main
```
After CI green on this commit and local gates pass, tag phase-17 and push it. If required, push phase-16 tag separately. Never paste credentials in logs/chat.

## 6. Verification performed during package preparation and limitations

The preparation workspace had native GCC/binutils, not real NASM or QEMU. The previous reference fixture provides GAS equivalents for the unchanged NASM entry/ISR. The changed C source, actual GNU assembly context file, BIOS stages, linker script and selected target Makefile were compiled with strict native GCC -m32 in all seven variants. All layout audits passed; the same-toolchain normal rebuild compared byte-identically. The new architecture check and unsupported architecture rejection passed. All existing hosted tests and new case tests passed, including boot-map layout, bounds and modular tick wrap. This preparation does not independently prove real NASM binary equivalence, live CPU state, or QEMU results on the user's actual WSL or GitHub runner. Those are mandatory acceptance gates.

No 64-bit kernel, UEFI boot, SMP-safe locks, new user mode, APIC, NX enforcement or hardware security is implemented in this phase. The interface boundary is compile-time target selection, not a portable cross-architecture guarantee. VGA, PIC, PIT, PS/2 and UART are still hardware-specific; the selected adapter isolates the relevant CPU/boot/clock details while existing drivers remain. Additional target work is required in Phase 18–21. The Phase 21 scheduler port requires a functioning interrupt and timer path before parity can be accepted; coordinate any minimal APIC/timer dependency explicitly rather than silently assuming legacy hardware. The Phase 16 reference tag remains the rollback/debug reference.
