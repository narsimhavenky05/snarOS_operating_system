# snarOS — Phase 20: x86-64 Physical Memory Management

## Status and scope

Phase 19's corrected x86-64 UEFI boot, GDT, TSS, IDT, interrupt return,
breakpoint/IST recovery and fatal-exception regression passed on the
developer's WSL machine. Phase 20 extends that design, not the old
32-bit code. The original i686 sources and the Phase 19 dispatcher remain
untouched.

Preparation status: strict x86-64 ELF/PE builds, earlier hosted tests,
Phase 20 hosted tests, linked-code relocation exercise and binary audits
passed. Actual image construction and QEMU/OVMF execution of Phase 20
must still be performed on the developer's WSL installation/CI.

| Component | Implementation | Acceptance |
|---|---|---|
| UEFI map processing | Variable-stride descriptors, checked arithmetic, reserved precedence | Synthetic and actual boot map |
| Physical addresses | uint64_t addresses; 4 KiB frames; CPU width and 64 GiB policy ceiling | Above-4-GiB synthetic allocation |
| Reservations | Nonconventional/runtime ranges, first MiB and boot regions excluded | Reservation tests and boot checks |
| Bitmap allocator | Eligibility and allocation bitmaps | Boundaries, exhaustion, reuse |
| Contiguous allocation | First-fit, power-of-two frame alignment, optional ceiling | Model stress and boot test |
| Free protection | Validate full run before changing bits | Atomic rejection, double-free, alignment tests |
| Statistics | Managed, allocated, free frames and limit | Bitmap recount and serial evidence |
| Stress testing | 20,000 deterministic host operations, 256-frame live stress | Host and QEMU gates |
| Position independence | Execute actual linked PMM at two nonzero host bases | Relocated ELF test |
| Regression | Normal OVMF boots 128M/512M; three prior fatal variants | PHASE 20 PMM REGRESSION PASS |

## 1. Why physical memory management is needed

The CPU executes instructions using virtual addresses while the RAM controller
deals with physical memory. Firmware describes which physical ranges are RAM,
reserved, runtime firmware, ACPI, or device apertures. Assuming that every
address from zero to installed RAM size is free could give kernel, firmware
or framebuffer pages to an unrelated caller.

A physical memory manager (PMM) tracks ownership of physical frames. A
virtual memory manager (VMM) will later map frames into virtual address spaces.
Allocation in this phase returns an integer physical address; it does not
create a virtual mapping, clear that RAM page or grant user-space access.
The kernel retains the firmware-provided page tables from Phase 18.

## 2. Architecture and data flow

```text
UEFI GetMemoryMap + ExitBootServices (Phase 18)
        |
        v
boot64 { map_base, map_size, descriptor_size, descriptor_version,
         kernel_base/size, stack_base/size, map_capacity, framebuffer }
        |
        v
boot64_validate + CPU64 initialization + INT3/IST (Phases 18–19)
        |
        v
pmm64_boot_init()
        | CPUID physical-width policy
        | validate + normalize final memory map
        | exclude protected physical regions
        v
eligible bitmap + allocated bitmap + statistics
        |
        +--> pmm64_alloc(count, alignment, ceiling, out)
        +--> pmm64_free(address, count)
        +--> pmm64_is_managed / pmm64_is_allocated / pmm64_stats
        |
        v
Boot self-test: allocate, check, free, reuse, aligned run, leak check
        |
        v
Existing GOP stripe + success markers
```

The kernel and both bitmap arrays are allocated by the loader before
ExitBootServices. They reside in the ELF RW zero-filled storage and remain
reserved. No physical allocation is needed just to initialize the allocator.
This avoids a circular dependency.

| File | Responsibility |
|---|---|
| arch/x86_64/include/pmm64.h | Contract, structures, capacities and API |
| arch/x86_64/memory/pmm64.c | Portable nonprivileged bitmap algorithm and normalization |
| arch/x86_64/memory/pmm64_boot.c | CPUID cap, boot reservations, bitmap storage, self-test and stats |
| arch/x86_64/kernel/kernel64.c | Calls initializer after Phase 19 success |
| arch/x86_64/target.mk | New objects and test steps |
| scripts/phase20-audit.py | ELF bitmap geometry, BSS and ownership-span audit |
| scripts/phase20-host-test.sh | Hosted and relocation test entry point |
| tests/phase20/test_pmm64.c | Reference-model and malformed-input tests |
| tests/phase20/test_runner.py | Regression log acceptance tests |
| tests/phase20/test_relocated.py | Executes actual linked PMM at two nonzero bases |
| scripts/phase18-qemu.py | Adds PMM markers, statistics and RAM growth assertion |
| .github/workflows/snaros-regression.yml | Same single active x86-64 CI job |

## 3. UEFI memory map processing

The final memory map was collected before ExitBootServices, with a fresh map
key. Phase 20 consumes that saved map; it does not call boot services again.
Each descriptor has a known 40-byte prefix followed by firmware extension
bytes. OVMF often supplies a 48-byte stride. Walking the map by the size of
the C structure rather than the descriptor stride is wrong. The decoder
copies the known prefix byte-by-byte, advances by stride and ignores compatible
trailing bytes.

The allocator rejects a truncated map, zero/short/misaligned stride, invalid
page alignment, zero page count and integer overflow. Existing boot64
validation additionally verifies the boot ABI, descriptor version, capacity
and coverage of loader allocations. The PMM boot wrapper expects this validated
boot record.

The initial rule is intentionally stricter than the full UEFI post-exit
reclamation policy: only type 7 (EfiConventionalMemory) is eligible, excluding
descriptors with EFI_MEMORY_RUNTIME. We do not reclaim loader pages,
boot-services memory, ACPI reclaimable memory, persistent memory or unknown
types. Safe reclamation is a later engineering milestone.

Normalization:
1. Validate all descriptors and explicit reservations before setting bits.
2. Clear both bitmaps.
3. Union eligible conventional ranges, clipping at the address ceiling.
4. Subtract nonconventional and runtime ranges in a second pass.
5. Subtract the first MiB and explicit reservations, rounding outward.
6. Count unique eligible bits and record the upper searchable bitmap word.

A conflicting reserved descriptor always wins, independent of its order.
Repeated conventional ranges do not inflate the count. Gaps and addresses
outside the policy ceiling remain unavailable.

## 4. Geometry and state

Physical frame size = 4096 bytes (4 KiB). A page-aligned physical address
divided by 4096 is its frame index.

```text
word = frame_index / 64
bit  = frame_index % 64

eligible allocated  meaning
   0         0       excluded / reserved / absent
   1         0       free usable frame
   1         1       owned allocated frame
   0         1       invalid state
```

64 GiB / 4 KiB = 16,777,216 possible frame indices.
16,777,216 / 8 = 2 MiB per bitmap; total 4 MiB static BSS for two maps.
This is a chosen bootstrap geometry, not a hardware limit or installed RAM
size. CPUID extended leaf 0x80000008 supplies the physical-address width on
supported CPUs. Phase 20 chooses the smaller of CPU width and 64 GiB,
or a conservative 4 GiB ceiling when that leaf is unavailable. Addresses
above 4 GiB are not truncated. The long-term policy may use sparse metadata
rather than a dense bitmap.

The bitmap represents holes without assuming every indexed address is RAM.
Managed-frame count is the actual union after reservations, not the bitmap's
representable capacity.

## 5. Reserved memory protection

| Region | Policy |
|---|---|
| First MiB including frame zero | Excluded |
| ELF kernel code/data/BSS, GDT, TSS, IDT, IST and bitmaps | Entire kernel allocation excluded |
| Bootstrap stack | Full 64 KiB excluded |
| Boot information | Containing physical page excluded |
| Saved UEFI map | Entire allocated buffer, not just bytes used |
| GOP framebuffer | Entire reported touched-page interval excluded |
| Nonconventional/runtime descriptors | Excluded, including intersections with type 7 |

Explicit reservations use floor(base/4096) and ceil((base+length)/4096).
Even a one-byte reservation makes the containing page unavailable.
Construction rejects overflow rather than wrapping. The boot wrapper checks
every page in protected ranges that lies within its physical ceiling.

## 6. API and algorithm

```c
int pmm64_alloc(struct pmm64 *p, uint64_t count,
               uint64_t alignment, uint64_t ceiling, uint64_t *out);
int pmm64_free(struct pmm64 *p, uint64_t address, uint64_t count);
```

Success is 1, failure is 0. Count and alignment are measured in frames;
alignment must be a nonzero power of two. Ceiling is an exclusive physical
byte limit rounded down to a page, with zero selecting the configured maximum.
One ordinary frame uses count=1, alignment=1, ceiling=0. Eight frames with
alignment=8 obtain a 32 KiB aligned contiguous run if available.

First-fit scans words of eligible & ~allocated, skipping zero words and
finding the first set bit. A candidate is aligned. If a contiguous run
encounters an unavailable frame, search resumes beyond that frame. Only
once every frame is free are the allocated bitmap and count updated.
Failures preserve both state and the caller's output address.

Free rejects an unaligned address, zero count, overflow/out-of-range span,
noneligible frame, unallocated frame and any invalid element in a run.
It validates the whole run before mutating anything. The allocator tracks
ownership per frame, not per allocation handle or task identity; valid
allocated subranges can be freed. Later ownership mechanisms must ensure
only the appropriate caller can release frames.

Invariants:
- Allocated is a subset of eligible.
- Free = managed - allocated.
- Totals equal bitmap population counts.
- No eligible bits outside the configured limit or in the first MiB.
- Search ceiling equals the end of the highest eligible word clipped to the limit.

The independent pmm64_check routine recounts bitmaps. Allocation does not
create mappings, initialize RAM contents or acquire locks. Phase 20 retains
the single bootstrap CPU with IF=0. Before interrupt-driven or multicore
allocation, explicit serialization is required.

## 7. Actual boot self-test

The normal kernel uses the real validated UEFI memory map. It allocates 256
individual frames, checks ordering and ownership, releases alternating frames,
verifies exact reuse while the others remain allocated, then releases all
256. An aligned eight-frame run exercises contiguous allocation and full-run
free. Invalid count/alignment, a request below the low-memory limit, invalid
free and double-free are rejected. It never writes to the allocated physical
frames under firmware page tables.

The final counters must equal the initial state: zero live allocations, no
leaks, all managed frames free, independent recount passing. A failure
halts with an error marker. Phase 19's deliberate fatal variants still
stop before entering Phase 20.

## 8. Hosted and linked-image verification

- 48-byte strides, duplicate/unsorted conventional ranges, reserved/MMIO/runtime
  intersections, unaligned reservations and upper bound clipping.
- Above-4-GiB physical addresses and lower address ceilings.
- Malformed maps, overflow, aliasing, exhaustion/reuse, aligned runs,
  invalid frees and atomic free rejection.
- 20,000 deterministic random allocation/free operations against a separate
  per-page reference model; statistics checked after every operation.
- UBSan-enabled pure-C hosted execution.
- Prior Phase 18 loader/boot ABI and Phase 19 CPU/exception hosted tests.
- Binary audit for two 2 MiB, page-aligned, nonoverlapping arrays in a
  zero-filled RW ELF load segment within the loader allocation.
- Actual linked-code execution at two nonzero runtime bases: a Linux host
  harness maps the final ELF's load segments into two independently mapped
  virtual regions, applies RX/RW permissions and invokes the actual
  nonprivileged boot PMM initializer and allocation routines from runtime
  symbol addresses. The test checks static bitmap pointers, protected pages,
  allocation/free and failed reinitialization. It accesses no host physical
  memory. This check targets the class of position-independence failure
  encountered during Phase 19. It does not emulate UEFI or QEMU.
- Log parser rejects missing PMM markers, invalid/leaked statistics,
  duplicate counters, panic in a success log and failure to grow with RAM.
- Normal and three Phase 19 fatal test binary variants audited.

## 9. Installation and verification

In WSL, finish committing Phase 19 if not already committed. Review source
changes and omit unrelated notes, build artifacts and credentials. Then:

```bash
cd /mnt/c/Projects/snarOS
git status --short
git log -1 --oneline
bash "/mnt/c/Users/pc/Downloads/snarOS-Phase-20-apply.sh" --check
bash "/mnt/c/Users/pc/Downloads/snarOS-Phase-20-apply.sh"
make rebuild && make info
make regression
```

Installer verifies corrected Phase 19 active-source hashes, clean core paths,
and creates a backup under the user's home; it stops on unexpected changes.
The ZIP is a review overlay, not a standalone OS. No existing tags are
rewritten.

Expected retained and new output (not an actual QEMU transcript):

```text
PHASE 18 BINARY AUDIT PASS ...
PHASE 19 RECOVERY ADDRESS AUDIT PASS ...
PHASE 19 ISR AUDIT PASS ...
PHASE 20 PMM BINARY AUDIT PASS ...
PHASE 18 HOST TEST PASS
PHASE 19 HOST CPU TEST PASS
PHASE 20 HOST PMM TEST PASS
PASS: actual linked PMM executes at two nonzero runtime bases ...
PASS: OVMF boot 128M; conventional frames ..., managed/free frames ...
PASS: OVMF boot 512M; conventional frames ..., managed/free frames ...
PHASE 18 UEFI REGRESSION PASS
PHASE 19 NORMAL CPU BOOT PASS
PHASE 20 PMM QEMU BOOT PASS
PASS: fatal variant 1 ...
PASS: fatal variant 2 ...
PASS: fatal variant 3 ...
PHASE 19 CPU REGRESSION PASS
PHASE 20 PMM REGRESSION PASS
```

Both normal QEMU boots must show real-map setup, PMM counters, stress OK and
Phase 20 success, with more eligible memory at 512 MiB than 128 MiB. Inspect
actual counters:

```bash
grep 'SNAROS P20' build/x86_64/serial-128M.log
grep 'SNAROS P20' build/x86_64/serial-512M.log
```

The graphical QEMU window remains the green boot stripe, not an interactive
64-bit shell. The manual make run target still works when the new runtime
passes. Serial logs are copied on exit. If regression fails, preserve the
build folder and inspect logs first. CI continues the single x86-64 job
and retains normal/fatal logs.

After local regression passes:
```bash
git add arch/x86_64/include/pmm64.h arch/x86_64/memory/ arch/x86_64/kernel/kernel64.c arch/x86_64/target.mk scripts/phase18-qemu.py scripts/phase20-audit.py scripts/phase20-host-test.sh tests/phase20/ docs/phase20-x86-64-physical-memory.md .github/workflows/snaros-regression.yml
git commit -m "feat: implement x86-64 UEFI physical frame allocator and stress tests"
git status --short
```
Push from Windows Git Bash with the previously working credential manager,
then wait for green CI before tagging Phase 20.

## 10. Limitations and next phase

The 64 GiB dense bitmap, single-CPU model, conservative reclamation and no
RAM content initialization are explicit prototype boundaries. Higher physical
RAM is unmanaged. The above-4-GiB test is synthetic, not evidence of a real
above-4-GiB boot. Kernel-owned page tables, heap, interrupt scheduling,
userspace isolation, DMA/IOMMU, ACPI hotplug and SMP synchronization are
not implemented by this phase. The i686 implementation is historical only.

Next: Phase 21 — x86-64 Virtual Memory Management. Build kernel-owned PML4
and lower-level page tables; preserve boot/kernel/stack and required physical
mappings; replace CR3 with controlled tables; introduce page permissions,
translation/map/unmap and page-fault tests. PMM physical addresses must not
be treated as virtual pointers unless a valid mapping is established.

## References

- UEFI specification, Boot Services / memory allocation and GetMemoryMap:
  https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html
- UEFI ACPI specification 6.4, §15.3 (UEFI memory descriptor types):
  https://uefi.org/htmlspecs/ACPI_Spec_6_4_html/15_System_Address_Map_Interfaces/uefi-getmemorymap-boot-services-function.html
- Intel 64 and IA-32 SDM (CPUID / physical-address-size information and paging):
  https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html
