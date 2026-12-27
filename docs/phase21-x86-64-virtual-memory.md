# snarOS — Phase 21: Kernel-owned x86-64 virtual memory

## Checkpoint and scope

Phase 18 implemented the UEFI ELF64 loader, long-mode handoff, versioned boot
ABI and GOP output. Phase 19 installed the kernel's own GDT, TSS, IDT and
exception handlers. Phase 20 used the UEFI memory map to build a bitmap
physical frame allocator. The developer confirmed Phase 20 QEMU regression
passed. Phase 21 introduces a distinct kernel-owned paging root and protection
policy. The existing i686/BIOS implementation is not modified or built.

The migration of the *target architecture* is already established, but the
migration of all *kernel functionality* is incomplete. The old 32-bit heap,
keyboard, terminal/editor, scheduler and wait/synchronization facilities are
not automatically operational in the new 64-bit kernel. They must be separately
ported or replaced, alongside modern interrupt/timer drivers. Ring 3, SMP and a
userspace ABI remain future work.

## 1. Why virtual memory is separate from physical memory

PMM owns the pool of usable RAM: its allocation result is a physical address,
not necessarily an address the CPU can currently dereference. VMM owns how a
virtual address translates to a physical frame and which accesses are legal.
One physical page can have multiple virtual aliases. An unmapped virtual
address triggers a page fault even if its numerical value resembles RAM.

The previous phase deliberately did not dereference arbitrary PMM frames:
firmware page tables remained active after ExitBootServices, and the kernel
did not own their layout. Phase 21 fixes that dependency by installing its own
CR3 root. Firmware services remain unavailable and firmware-owned pages are
not reclaimed.

## 2. Four-level translation

A canonical 48-bit virtual address uses bits 47:39 for PML4, 38:30 for PDPT,
29:21 for PD, 20:12 for PT and 11:0 for the offset in a 4 KiB page. Bits 63:48
are a sign extension of bit 47. All four paging structures contain 512
eight-byte entries. Each occupies one 4 KiB physical page. The PD may terminate
a walk at a 2 MiB leaf, in which case bits 20:0 are the page offset.

    virtual address -> PML4 -> PDPT -> PD -> PT -> physical frame + offset
                                       |
                                       +---- 2 MiB leaf

CR3 contains the physical root address. Non-leaf entries are present,
supervisor and writable to permit leaf-level decisions. Leaf bits select
presence, writable, cache type and execute-disable; hardware may update
accessed/dirty bits. Permission bits in ancestors are deliberately uniform,
so the software translator can report the leaf permissions. No user pages,
global pages, PCID, five-level paging or 1 GiB pages are supported here.

## 3. Implementation order and file map

| File | Responsibility |
| --- | --- |
| arch/x86_64/include/vmm64.h | Types, flags, 4 KiB/2 MiB sizes, mapping API, test addresses |
| arch/x86_64/memory/vmm64.c | Host-testable four-level walker, transactional mapping and reclamation |
| arch/x86_64/memory/vmm64_boot.c | Runtime map layout, CPU feature validation, CR3 activation and hardware self-tests |
| arch/x86_64/memory/vmm64_probes.S | Deterministic faulting load, store and indirect branch, recovery labels |
| arch/x86_64/kernel/linker64.ld | Separate page-aligned ELF text, rodata and data PT_LOAD regions |
| arch/x86_64/cpu/cpu64.c | Exact controlled page-fault dispatch; all other faults remain fatal |
| arch/x86_64/kernel/kernel64.c | Invoke VMM after PMM and before GOP output |
| arch/x86_64/target.mk | Compile VMM, audit, host and six QEMU runs (normal at two RAM sizes plus four fatal variants) |
| scripts/phase18-qemu.py | Ordered log verification, bounds, fatal page-fault diagnostic checks |
| scripts/phase21-audit.py | Audit linked ELF permissions, table storage, relative addresses and CR3/TLB instructions |
| tests/phase21/ | UBSan, boundary/random/stress tests, parser tests, actual relocated linked-code execution |

### 3.1 Reserved bootstrap table pool

The map root and descendant tables need physical pages before arbitrary
physical RAM can safely be accessed. The bootstrap uses a statically reserved,
page-aligned 512-page (2 MiB) array inside the loader-owned kernel BSS. The
loader clears BSS and the PMM excludes the entire kernel image. This avoids
a circular dependency between the allocator and temporary firmware mappings.
The root is slot 0, other slots are allocated from an occupancy array. All
tables are zeroed on allocation. Table physical address = pool physical base
+ slot * 4096; the core accesses table memory through a separate virtual
pointer. The hosted tests intentionally use a simulated physical base above
4 GiB.

### 3.2 Mapping operations

vmm64_init validates storage alignment, physical width and bounds, and clears
the arena. vmm64_map accepts an aligned canonical nonzero virtual page, an
aligned physical frame, 4 KiB or 2 MiB size, and supported flags. It walks the
existing ancestors and allocates missing tables. It rejects occupied leaves,
conflicts with a large page, out-of-width addresses, unsupported flags and
writable+executable leaves. On allocation or conflict failure, every table
created by that operation is detached and released; earlier mappings survive.

vmm64_translate performs a bounded four-level walk, obtains the physical
offset and flags, and reports missing addresses without modifying output
parameters. vmm64_unmap only removes a 4 KiB leaf and prunes now-empty
ancestors. The raw core does not modify CR3, invoke INVLPG or allocate/free
physical data frames. The active wrappers invalidate translations before
reuse. An alias does not own its backing PMM frame; it must be removed before
freeing the frame. Huge-leaf splitting and physical ownership enforcement
for general mapping clients are intentionally deferred.

### 3.3 Identity-map layout and protection

The loader copies a zero-linked ELF to a runtime physical base. At this
stage the kernel remains at that identity address. The linker defines page
boundaries for text, read-only data, and writable data/BSS; all boundary
addresses are obtained using explicit RIP-relative LEA because an absolute
link-time address is invalid at the runtime base.

| Region | Permission |
| --- | --- |
| Kernel text | supervisor, read/execute, not writable |
| Kernel read-only data | supervisor, read-only, NX |
| Kernel data/BSS and table pool | supervisor, writable, NX |
| Bootstrap stack | supervisor, writable, NX |
| Boot handoff and memory map | supervisor, read-only, NX |
| PMM-eligible conventional RAM | supervisor, writable, NX; 2 MiB leaves when aligned and fully eligible |
| GOP framebuffer | supervisor, writable, NX; UC PAT slot |
| Null page, reserved holes, unused virtual aliases | unmapped |

No identity-map coverage is inferred from the largest RAM address. Only
consecutive PMM-eligible frames are mapped; reserved ranges are separately
mapped only when needed by the kernel. MTRRs remain firmware-configured;
ordinary RAM uses the inherited PAT slot 0 (must be WB), and the framebuffer
uses a UC slot among the first four entries. This is a bootstrap cache
policy, not a general MMIO mapper. The entire direct map remains supervisor.

### 3.4 Paging handover

The CPU must support NX and PAT, canonical 48-bit paging, and a physical
width of 32–52 bits. PCID and LA57 are rejected rather than silently changed.
The implementation verifies the table pool is within the writable kernel
span, validates key software translations, and checks IF=0. It enables
EFER.NXE, clears CR4.PGE to remove firmware global mappings, loads the new
CR3 and sets CR0.WP. It reads back CR3, NXE, WP and PGE. NX prevents execution
of data pages; WP makes supervisor writes obey read-only permission too.
CR3 switch and INVLPG/CR3 reload are privileged operations, not simulated
by the host tests.

### 3.5 Hardware page faults and rollback

Two PMM frames are allocated after the handover, initialized via their
identity map, then mapped at a canonical high-half scratch address. Writes
through the alias must change the backing frame; after unmap and remap the
same address must refer to the other frame. The alias uses INVLPG and unmap
reloads CR3 before intermediate tables can be reused.

Three deliberately induced vector-14 conditions exercise CPU enforcement:

| Test | Error code | Why |
| --- | --- | --- |
| Load from absent alias | 0x0 | Supervisor read, non-present |
| Store to present read-only alias | 0x3 | Supervisor write, protection violation |
| Jump to present NX alias | 0x11 | Supervisor instruction fetch, protection violation |

The handler recovers only when the test is armed, CR2, error, saved RIP,
selectors and stack bounds match exactly. The assembly NX probe uses JMP,
not CALL, so the original return address remains on the C stack. All
unexpected faults continue to the existing panic path and log CR2. A fourth
fatal build intentionally reads an unarmed absent page at
0xffff900000100000; the regression requires vector 14, error 0 and that
exact CR2. The test verifies that no successful boot marker follows the panic.
Finally both test frames are released and the PMM free/allocated totals and
page-table pool occupancy must match the pretest values.

## 4. Architecturally relevant references

- Intel 64 and IA-32 Software Developer's Manual, Volume 3, paging and
  translation-cache invalidation, page protection, execute-disable,
  page-fault exception: https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html
- UEFI specification (memory map and ExitBootServices):
  https://uefi.org/specifications

## 5. Regression procedure and evidence

Run in WSL from the repository root:

    make ARCH=x86_64 rebuild
    make ARCH=x86_64 regression

The regression performs all previous Phase 18–20 binary and hosted checks,
checks the actual linked Phase 21 kernel, tests 4 KiB/2 MiB page mapping,
bounds, collisions, W^X, table-pool exhaustion rollback and 12,000
deterministic randomized operations, validates the log parser, and executes
the actual linked VMM core at two nonzero process addresses. QEMU must then
boot normal configurations at 128 MiB and 512 MiB, execute the page-table
handover and all three recoverable page faults, draw GOP successfully, and
pass the three Phase 19 fatal variants plus the Phase 21 fatal variant.
GitHub CI remains x86-64-only, preserving normal and fatal serial logs.

Expected success (only after actual QEMU tests):
    PHASE 21 VMM QEMU BOOT PASS
    PASS: fatal variant 4; vector 14, error 0x0, diagnostic halt
    PHASE 21 VMM REGRESSION PASS

Evidence from the preparation workspace: strict freestanding compilation,
linked normal/variant binary audits and hosted regression passed. The
preparation workspace has no QEMU/OVMF or FAT image tools; it did not run
real privileged paging or firmware tests. The developer's WSL regression
and CI are the acceptance gates. The normal and fatal build logs are
retained locally under build/x86_64; failure output is not suppressed.

## 6. Known limitations and next work

- Bootstrap CPU only; interrupts remain disabled. No APIC, timer, preemption
  or shootdown across cores. The table pool is fixed at 2 MiB and fails
  if unusually fragmented memory exceeds its capacity.
- No higher-half kernel relocation, per-process address spaces, kernel
  heap, page replacement, copy-on-write, page sharing, user access or
  demand paging. No general-purpose MMIO/cache API or UEFI runtime remapping.
- PMM manages at most 64 GiB of eligible conventional memory. VMM maps
  that eligible RAM and explicit boot resources; firmware RAM is not reclaimed.
- W^X is a leaf mapping policy, not a global alias ownership policy.
  Raw mapping functions are private bootstrap mechanisms. Future callers
  need ownership and privilege checks; an arbitrary kernel caller can
  otherwise arrange conflicting aliases.
- Stack guard pages and page-table protection against arbitrary kernel
  writes are future work. Kernel RW data and table pool remain writable.
- NX/PAT and supported four-level features are mandatory in this prototype.
  QEMU on a standard OVMF configuration is the target; no physical-hardware
  compatibility claims are made.
- Phase 22 can build a dynamic kernel heap on VMM/PMM. Subsequent phases
  migrate hardware interrupts, modern timers and the scheduler; the order
  must account for their dependencies.

The old i686 code remains intact as a historical baseline. Completion
means passing tests for this phase, not production-ready OS or full
functional migration.
