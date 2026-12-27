# snarOS — x86-64 platform services and kernel shell
## Phases 24–30: engineering implementation and verification guide

**Scope:** independently implemented, single-bootstrap-processor, ring-0
x86-64 UEFI experimental kernel targeting QEMU Q35/OVMF. This checkpoint
preserves the Phase 18–23 loader, CPU exception diagnostics, PMM, paging,
heap and local APIC. Frozen i686 remains untouched. The UEFI boot ABI
changes from version 1 to 2: build the loader and kernel together.

## 1. Architecture and initialization order

    UEFI application (PE32+)
      -> load ELF64; reserve stack, boot info and memory map
      -> capture GOP and ACPI 2.0 RSDP
      -> ExitBootServices
      -> long mode, GDT/TSS/IDT, CPU exceptions
      -> physical memory allocator
      -> parse RSDP/XSDT/MADT/HPET under firmware mappings
      -> snarOS page tables, NX/WP
      -> heap and Local APIC self-tests
      -> I/O APIC routing and HPET-calibrated LAPIC timer
      -> initialize PS/2 keyboard and its IRQ route
      -> guarded tasks, preemption, synchronization test
      -> GOP console and interactive kernel shell

ACPI pointers refer to firmware-owned memory, not to the PMM direct map.
Parse before changing CR3 and copy the needed topology into kernel-owned
storage. Map only needed MMIO pages after paging becomes active. Configure
routes before enabling external interrupts; then run the timer and tasks.

## 2. Phase 24 — ACPI and I/O APIC

The firmware describes interrupt topology, rather than guaranteeing one
particular register address. The I/O APIC maps device interrupt inputs
(global system interrupts or GSIs) to Local APIC vectors.

### Files and implementation

- include/boot64.h: add a 64-bit physical RSDP pointer; ABI version 2,
  size 136 bytes. Existing field offsets and descriptor prefix stay intact.
- uefi/loader.c: identify the UEFI ACPI 2.0 configuration GUID and capture
  the RSDP address before ExitBootServices.
- platform/acpi64.c: callback-based, bounds-checking parser. Decode
  little-endian fields without relying on packed structure layout.
- platform/platform64.c: restrict firmware reads to described firmware RAM;
  compare the MADT Local APIC address with the processor's APIC base; map
  I/O APIC registers, mask entries, configure IRQ1.
- memory/vmm64_boot.c: explicit high-half MMIO aliases, rejecting PMM RAM,
  existing identity aliases and unapproved virtual ranges. MMIO is
  supervisor RW/NX and uncacheable using a verified PAT slot.

RSDP validation checks signature, ACPI revision, the legacy 20-byte checksum,
extended length and checksum. XSDT checks the header, checksum, bounded
size and eight-byte entries. MADT verifies record length and represents
local APIC/x2APIC processor entries, I/O APIC entries, ISA source
overrides and a Local APIC base override. HPET checks its table and
system-memory address structure. Unknown records are skipped only if
their declared length fits the table. Duplicate I/O APIC addresses,
IDs/bases, duplicate ISA overrides and reserved polarity/trigger flags
are rejected.

The I/O APIC uses an index register at offset 0 and a data window at 0x10.
Read hardware version, ID and redirection capacity; reject overlapping
GSI ranges. All routes start masked. ISA IRQ1 gets vector 0x31; source
overrides determine GSI, polarity and trigger. Conforming ISA defaults
are active-high and edge-triggered. The destination is the BSP's eight-bit
physical APIC ID. The old PIC stays masked. Only acknowledge an in-service
real timer or keyboard interrupt, never the spurious vector.

**Acceptance:** hosted malformed-table fixtures. Actual boot must show
SNAROS P24 ACPI MADT IOAPIC OK and SNAROS P24 ISA IRQ1 ROUTE OK; real IRQ1
delivery is exercised by QMP keyboard input. No AP startup, interrupt
remapping or generalized PCI-device routing is provided.

## 3. Phase 25 — Modern hardware timer

The HPET table gives its physical MMIO base. Read the HPET capability
register for period (femtoseconds) and 64-bit main-counter support.
Reject invalid periods/capabilities. Disable legacy replacement mode,
enable the counter and use a bounded polling window. Local APIC timer
divider is 16. Calibration computes a countdown for approximately 10 ms:

    HPET increments = ceil(10^13 femtoseconds / period)
    LAPIC elapsed = 0xffffffff - current_count
    LAPIC periodic initial count = LAPIC elapsed

The timer LVT is masked during calibration and programmed for periodic
delivery at vector 0x40. Lower TPR only after task and keyboard services are
ready. IRQ0 is not the PIT on this path: each Local APIC tick increments a
64-bit counter, sends EOI and calls the scheduler. Sleeping tasks use
signed deadline subtraction with bounded intervals.

**Acceptance:** SNAROS P25 HPET CALIBRATION OK, SNAROS P25 TIMER IRQ OK,
a real tick delta >=3 and worker sleep/wake. This is an approximate 100 Hz
target, not wall-clock accuracy. TSC deadline, RTC, HPET comparator
interrupts and hardware fallback are future work.

## 4. Phase 26 — 64-bit kernel tasks and context switching

Task metadata contains state, saved interrupt-frame pointer, stack
boundaries, sleep deadline, wait channel and run count. Eight slots
include bootstrap and idle. Allocate four 4 KiB PMM frames per task,
map RW/NX at a dedicated high-half slot above one unmapped guard page
(0xffffa10000000000 arena). Failed allocation rolls back its subset.

The ISR ABI remains 176 bytes: 15 GPRs, normalized vector/error words,
then RIP/CS/RFLAGS/RSP/SS. While IF is disabled, assembly aligns RSP and
calls C. The dispatcher now returns the selected frame pointer in RAX.
Assembly sets RSP to RAX before popping registers and IRETQ. The same
mechanism preserves Phase 19 exception recovery. A synthetic first frame
uses code selector 8, data selector 16, RFLAGS 0x202, a RIP-relative
trampoline and a stack satisfying the SysV entry alignment contract.
The trampoline calls the entry function, marks DONE and schedules away.

Check incoming frame and saved RSP against the current stack bounds.
Release a DONE task only from another stack; validate unmap ownership,
flush the local TLB and return physical frames. A third test worker
reuses a slot, sleeps while holding a heap allocation, verifies its data,
then exits. The test checks PMM counts return to their baseline after
reaping. Idle's stack is intentionally retained. No FPU/SIMD context is
saved; compilation uses -mgeneral-regs-only.

**Acceptance:** SNAROS P26 GUARDED TASKS OK follows stack allocation,
execution, reaping, reuse and PMM accounting. The guard-page absence is
checked, but no destructive guard-overflow exception is injected.

## 5. Phase 27 — Preemptive scheduler

States: UNUSED, READY, RUNNING, SLEEP, BLOCKED, DONE.
Round robin on a single CPU: timer interrupts save the current context,
wake due sleepers, choose a runnable slot and restore that frame. Software
vector 0xF2 yields, blocks or sleeps without APIC EOI. Timer EOI happens
before switching with IF disabled. Idle (STI/HLT) is selected only when
ordinary tasks are not runnable.

The two worker tasks contain busy loops requiring the other worker's
progress, forcing timer-based preemption; simply implementing cooperative
yield cannot pass. The bootstrap wait is bounded. A sleep or blocked task
is not runnable until its deadline/channel is awakened. DONE tasks are
not selected again. Reaping takes place on bootstrap's stack.

**Acceptance:** SNAROS P27 PREEMPTION OK and timer-origin context switch
count >=2. No priorities, affinity, user processes, separate CR3 per task,
SMP or real-time guarantees yet.

## 6. Phase 28 — Synchronization and allocator serialization

Save RFLAGS and clear IF for a single-BSP critical section, restoring
the original interrupt state afterward. The resource predicate and
transition to BLOCKED run in the same critical section, avoiding a
lost wake between check and registration. A matching channel can wake one
blocked task; when resumed the waiter checks its predicate again.

A semaphore consumes a token or blocks; signaling supplies a token,
rejects overflow and wakes a matching waiter. Mutex owner ID is task
ID plus one (zero means unowned). Recursive acquisition and non-owner
unlock fail. Contention blocks. Slot-order wakeups are not FIFO; no
priority inheritance or SMP memory-ordering guarantees. These APIs serve
trusted kernel tasks, not IRQ handlers.

Worker A holds a mutex across sleep, releases it, then sleeps again while
B waits on a zero-count semaphore. B wakes after unlock and signal. Verify
shared counter ==3, both workers completed and >=2 actual block
transitions. Heap public wrappers now preserve caller IF while
serializing PMM/VMM/heap transactions; no ISR allocation is supported.

**Acceptance:** SNAROS P28 SYNC OK, recorded block count >=2.

## 7. Phase 29 — IRQ-driven keyboard and GOP console

GOP is a pixel framebuffer, not VGA text memory. Render an original
compact 5x7 printable ASCII glyph set enlarged to 10x14 pixels within 12x16
cells; use validated framebuffer dimensions and stride, RGBX/BGRX
format, line wrap, clear, backspace, scrolling and a steady underline cursor. Serial mirrors actual
ASCII. All 95 printable ASCII characters have distinct glyphs, including
33 non-letter/non-digit characters (space and punctuation). Uppercase and lowercase
are rendered separately; characters outside printable ASCII fall back to a question mark.
The shell owns console
output, and panic output remains serial. The implementation is a
development console, not a font engine or graphical desktop.

PS/2 compatibility driver: disable controller ports, drain stale data,
configure translated scan-code set 1, request keyboard set 2 using
bounded ACK/resend exchanges, enable scanning, then configure IRQ1.
The handler checks status and ignores auxiliary/error data. Decode
make/break events; enqueue characters in a 128-entry ring (127 usable).
On overflow drop new characters instead of overwriting unread data.
Independent shifts, Caps Lock, Num Lock, number row, symbols, keypad,
space, Enter and Backspace are supported. Consume extended prefixes
safely. Keypad Enter/divide work; navigation/function keys have no shell
editing action. Lock LEDs, USB HID, international layouts and complete
previous i686 multiline-editor functionality remain pending.

**Acceptance:** SNAROS P29 PS2 IRQ QUEUE READY plus actual QMP input
reaching the shell. Hosted scan-code tests exercise modifiers and keypad.
Hosted framebuffer tests check all 95 distinct glyphs, uppercase/lowercase,
RGB/BGR, stride padding, cursor, wrapping, scrolling, backspace, clear and
serial fallback. A real QEMU display inspection is still manual.

## 8. Phase 30 — Kernel shell

The bootstrap kernel task owns the shell. Sleep for one timer tick when
the keyboard queue is empty. A 128-byte line buffer accepts printable
ASCII, backspace and Enter. The parser separates the first command word
from the argument. Commands are case-sensitive. No arbitrary memory/disk
write operations.

| Command | Behavior |
| --- | --- |
| help | list commands |
| mem | PMM free and allocated frame counts |
| time | timer ticks and timer preemption count |
| ps | numeric task ID, state, run count (1 READY, 2 RUNNING, 3 SLEEP, 4 BLOCKED, 5 DONE) |
| echo text | print the argument |
| clear | clear GOP |
| version | architecture and phase |

Serial SNAROS P30 CMD lines record actual command execution. QEMU injects
keyboard make/release events for help, echo with backspace, mem, time
and ps, and checks their outputs. This is a ring-0 diagnostic shell,
not a userspace terminal. No executable loader, shell pipes, filesystem,
process isolation or security boundary is implied.

## 9. Verification and acceptance

| Layer | Evidence |
| --- | --- |
| Strict compilation | GCC -Werror; ELF64 and PE32+ link |
| Linked binary audit | Phase 18–23 checks; ISR uses RAX-selected frame, subsystem symbols, RIP-relative callbacks |
| Hosted tests | existing phases, malformed ACPI rejection, I/O APIC flags, scan-code states and keypad, negative boot-marker/counter tests |
| QEMU normal | 128 MB and 512 MB OVMF boot, actual IRQ/scheduler progress, QMP command responses |
| QEMU fault variants | prior four fault tests with expected vector/error/diagnostic halt |
| GitHub Actions | single x86-64 job, serial and emulator logs retained |

Preparation workspace supports compile/audit and hosted tests. QEMU,
OVMF and image tools are absent here. Actual IRQ delivery, context
switching, framebuffer and QMP shell tests must pass locally in WSL
and CI before calling the phases complete. No physical-hardware or SMP
validation is claimed.

## 10. Installation and verification

From Ubuntu/WSL at /mnt/c/Projects/snarOS:

1. Commit the tested Phase 22–23 checkpoint first.
2. Run the apply script with --check. It verifies Git cleanliness and
   normalized active-source hashes without altering files.
3. Run it normally. The installer backs up replacements under a unique
   directory in home, makes atomic replacements, and rolls back interrupted
   writes. It does not modify i686.
4. Run make rebuild, make audit host-test, then make regression.
5. Run make run and type commands in QEMU for framebuffer verification.
6. Only after passing, commit the relevant sources/docs and push using
   the established Windows Git Credential Manager workflow.

Expected final messages (only emitted after full regression):

    PHASE 24 ACPI IOAPIC REGRESSION PASS
    PHASE 25 HARDWARE TIMER REGRESSION PASS
    PHASE 26 TASK CONTEXT REGRESSION PASS
    PHASE 27 PREEMPTIVE SCHEDULER REGRESSION PASS
    PHASE 28 SYNCHRONIZATION REGRESSION PASS
    PHASE 29 KEYBOARD CONSOLE REGRESSION PASS
    PHASE 30 KERNEL SHELL REGRESSION PASS

For a runtime error examine build/x86_64/serial-128M.log,
serial-512M.log and corresponding qemu logs, or fault-variant logs.
Do not skip checks or advance the checkpoint before root-cause diagnosis.

## 11. Remaining migration

The active runtime is x86-64 UEFI only and several 32-bit features are
ported; parity is not complete. Future work: platform fallback for systems
without HPET/i8042, SMP and per-CPU state, ring 3 and process address
spaces, syscall ABI, user ELF loading, storage/filesystems, USB,
networking, desktop graphics, physical hardware tests, and production
security. No claim of production-grade OS or historical feature parity.

### References

- UEFI/ACPI specifications: https://uefi.org/specifications
- ACPI System Description Tables and MADT: https://uefi.org/sites/default/files/resources/ACPI_Spec_6_3_A_Oct_6_2020.pdf
- Intel 64 and IA-32 Software Developer's Manual, Vol. 3: https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html
- QEMU QMP protocol: https://www.qemu.org/docs/master/interop/qmp-spec.html

### Phase 30 console correction

The initial Phase 24–30 package used uppercase-only letter bitmaps. This
made lowercase command input appear uppercase on screen even though
keyboard decoding and shell parsing were correct. The correction replaces
case folding with direct ASCII-to-glyph indexing (32–126) and adds a
nonblinking underline cursor. Before moving the cursor, redraw the old
cell from the backing text grid; after rendering, draw the new cursor.
The cursor is not stored as text, so scrolling and clearing cannot copy
its pixels into another cell. Navigation arrows and multiline command
editing remain unimplemented; the shell is still case-sensitive.
