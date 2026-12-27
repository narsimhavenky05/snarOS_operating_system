# snarOS — Phase 22 + Phase 23
## Kernel heap and Local APIC interrupt foundation

### Checkpoint and scope

The developer confirmed the Phase 21 virtual-memory regression. snarOS now
has a UEFI/ELF64 bootstrap, kernel CPU descriptor tables, CPU exception
diagnostics, a physical frame allocator and its own four-level paging root.
The combined package builds on that exact x86-64 checkpoint. It does not
alter, compile, or revive the frozen i686/BIOS branch. The existing x86-64
CI job remains the only active architecture job.

Two phases share one installer and one regression command, but each has
its own implementation and evidence. Phase 22 initializes the kernel heap
while IF=0. Phase 23 then initializes the bootstrap processor's Local APIC and
temporarily enables interrupts for a bounded self-IPI test. Phase 23 is
deliberately the **Local APIC foundation**, not the entire external
interrupt-controller subsystem: ACPI/MADT discovery, I/O APIC routing,
timer programming and SMP remain separate tasks.

## Phase 22 — x86-64 kernel heap

### 1. What problem does the heap solve?

PMM allocates physical RAM in 4096-byte frames. VMM maps pages into
virtual address space with selected permissions. A kernel often needs
objects much smaller than a page, such as queue entries, task descriptors
and device state. Allocating a full frame for each object wastes memory.
The heap subdivides a contiguous virtual arena into variable-sized blocks
while obtaining physical backing lazily from PMM through VMM. Kernel
objects do not need physically contiguous backing.

       kmalloc / kcalloc / krealloc / kfree
                        |
               variable-size heap blocks
                        |
             high-half virtual heap range
                        |
                 VMM: 4 KiB RW/NX pages
                        |
             PMM: independent physical frames

### 2. Implementation files

| File | Purpose |
|---|---|
| arch/x86_64/include/heap64.h | Heap state, allocator APIs, stats and growth callback contract |
| arch/x86_64/memory/heap64.c | Nonprivileged heap algorithm and metadata validator |
| arch/x86_64/memory/heap64_boot.c | Kernel heap initialization, public wrappers, bootstrap self-tests |
| arch/x86_64/memory/vmm64_boot.c | Mapping committed heap suffix, per-page physical ownership, rollback and verification |
| tests/phase22/test_heap64.c | Hosted UBSan, boundary tests, corruption test and deterministic randomized tests |
| tests/phase22/test_relocated.py | Execute actual linked heap and APIC cores at two nonzero runtime bases |

### 3. Virtual layout and ownership

The reserved heap interval starts at 0xffffa00000000000 and has a 16 MiB
capacity. This does not allocate 16 MiB of RAM immediately. The arena begins
with zero committed bytes. Growth is page aligned; when sufficient capacity
remains, small growth requests obtain at least four pages (16 KiB). Each
backing frame comes from PMM, already has a supervisor RW/NX identity map,
and gains a separate supervisor RW/NX heap alias. New pages are zeroed.
The VMM tracks each backing frame in a private array and never treats the
heap's virtual address as a physical address.

If PMM allocation or VMM mapping fails midway, previously created aliases
are removed in reverse order, the local translation caches are invalidated
by the existing unmap path and frames are returned to PMM. The heap does
not publish a larger committed size until the suffix is completely mapped.
If rollback itself violates an invariant, the kernel halts rather than
continuing with ambiguous ownership. An intentional boot-only failure
after two mapped pages checks that pool occupancy, PMM stats and mappings
all return to their original values.

### 4. Metadata and allocation

Every block has a 32-byte header:

| Field | Meaning |
|---|---|
| span | Total block bytes, including header; always a multiple of 16 |
| prev | Previous block span, zero for the first block |
| requested | Caller-requested bytes, or zero for a free block |
| seal | Address/metadata-derived accidental-corruption check |

A first-fit walk locates sufficient free space. Requests are rounded to
16-byte granularity. A larger free block is split only if the remainder
can hold a valid header plus a 16-byte payload. Updating boundary metadata
makes neighboring blocks discoverable without a separate free-list pointer.
The heap validates the entire chain before operations: bounds, aligned
spans, previous-block links, requested length, seal and absence of adjacent
free blocks. This design prioritizes simple verification over performance.

Free validates a pointer by walking from the trusted arena base and matching
an allocated block's exact payload start. It rejects interior pointers and
double frees when the original block is no longer allocated. Coalescing
merges adjacent free blocks and repairs the next block's previous-span
field. It reduces external fragmentation but does not guarantee that all
fragmentation disappears.

### 5. Allocation interface

- kmalloc(n): reserves n bytes, 16-byte aligned. Zero-sized or infeasible
  requests return NULL.
- kcalloc(count, size): detects multiplication overflow before allocating,
  and initializes every requested byte to zero.
- kfree(p): NULL is accepted as a no-op; invalid non-NULL pointer or an
  unsafe interrupt-enabled call causes a diagnostic halt in the public
  kernel wrapper.
- krealloc(p, n): NULL behaves like allocation; zero size frees the block
  and returns NULL. A smaller block can split in place. Growth can consume
  its next free neighbor or allocate a new block, copying the old requested
  byte count. Allocation failure leaves an existing valid pointer intact.

Heap state is single-CPU, bootstrap serialized. The wrapper rejects heap
calls when IF=1; interrupt handlers do not allocate. There is no spinlock,
SMP-safe allocator, garbage collector, slab allocator, guard page per block
or general safe pointer recovery. A stale pointer reused at the same
address cannot be distinguished from the current owner. The seal is not a
cryptographic mitigation. Pages are retained after free for future reuse,
so live bytes may fall to zero while committed bytes remain nonzero.

### 6. Test strategy and acceptance

The hosted test checks alignment, invalid pointers, integer overflow,
zeroing a reused range, injected grow callback failure, realloc failure
preservation, metadata damage detection, splitting, coalescing and 20,000
deterministic randomized allocation/free/realloc operations against a
reference accounting model. It verifies live ranges never overlap and
payload patterns survive. The linked ELF test executes the actual
freestanding allocator at two arbitrary nonzero virtual bases, avoiding
the old mistake of testing only recompiled hosted code.

The real kernel self-test requests different block sizes, forces actual
PMM/VMM growth, checks physical ownership, runs 2048 deterministic operations,
frees every test allocation, verifies one coalesced free block, and checks
committed pages equal PMM frames retained by the heap. Before accepting
Phase 22 the real boot must produce all these ordered serial proofs:

    SNAROS P22 BACKING ROLLBACK OK
    SNAROS P22 GROW AND REALLOC OK
    SNAROS P22 HEAP BYTES 0x...
    SNAROS P22 HEAP FRAMES 0x...
    SNAROS P22 STRESS AND OWNERSHIP OK
    PHASE 22 HEAP PASS

The QEMU parser independently checks bytes are page aligned, larger than
16 KiB, within 16 MiB and exactly 4096 times the owned frame count.

## Phase 23 — x86-64 Local APIC interrupt foundation

### 1. Why Local APIC?

CPU exceptions are synchronous consequences of executing an instruction.
Hardware IRQs are asynchronous events, while an interprocessor interrupt
(IPI) is an interrupt message sent through an APIC. The Local APIC is
associated with each logical processor. It accepts interrupt vectors,
prioritizes them and tracks interrupts in service. An I/O APIC routes
external device interrupts; it is distinct and is not implemented here.

The old i686 8259 PIC code is not reused. CPUID and IA32_APIC_BASE identify
Local APIC capability and mode for the bootstrap processor. The xAPIC
access method uses an MMIO page, while x2APIC uses MSRs. A firmware-enabled
x2APIC mode is supported by the register abstraction without forcing a
mode conversion. The expected ordinary QEMU target is xAPIC.

### 2. Implementation files

| File | Purpose |
|---|---|
| arch/x86_64/include/apic64.h | APIC register offsets, vectors and register-bus interface |
| arch/x86_64/cpu/apic64.c | Register configuration, bounded self-IPI send, ISR and checked EOI policy |
| arch/x86_64/cpu/apic64_boot.c | CPUID/MSR checks, UC mapping, MMIO/MSR access, PIC masking and hardware self-tests |
| arch/x86_64/cpu/cpu64.c | Dispatch known APIC vectors through existing IDT/IRETQ path; unexpected vectors panic |
| arch/x86_64/memory/vmm64_boot.c | Narrow mapping for reserved LAPIC MMIO page |
| tests/phase23/test_apic64.c | Mocked APIC register-bus tests |
| tests/phase23/test_runner.py | Regression-log rejection tests |

### 3. Initialization sequence

1. Verify IF=0, CPU APIC/MSR support and the BSP flag in IA32_APIC_BASE.
   If already in x2APIC, require advertised x2APIC capability and global
   APIC enable. Otherwise obtain the xAPIC physical base from the MSR and
   map one supervisor RW/NX MMIO page at 0xffffb00000000000.
2. VMM rejects a PMM-eligible physical frame or existing identity alias
   for that MMIO address. Select an inherited PAT slot encoding UC,
   rather than treating controller registers as ordinary cacheable RAM.
3. Mask the two legacy PICs at ports 0x21 and 0xa1 and verify mask readback.
   No legacy IRQ route is enabled.
4. Inspect Local APIC version and supported LVT count. Reject unsupported
   counts and pre-existing in-service vectors instead of acknowledging
   firmware-owned interrupt state.
5. Set TPR to 0xd0: during the test only higher-priority classes can enter.
   Mask each supported LVT, stop its timer (initial count zero) and set
   the software-enable bit in SVR with spurious vector 0xff.
6. Record mode, ID and version and enable the dispatch policy. External
   routes are not configured; unexpected external vectors still panic.

Callback addresses are formed using explicit RIP-relative LEA because
snarOS' ELF is linked at zero and relocated by its UEFI loader.

### 4. Vector and end-of-interrupt policy

Vector 0xe1 is reserved for the self-IPI test. Vector 0xff is the spurious
vector. CPU dispatch accepts only those known vectors after the APIC is
ready and validates the saved kernel selectors, stack bounds and normalized
error. For a self-IPI, the handler also checks that the test is armed, IF
was enabled in the interrupted frame and the corresponding APIC ISR bit
is set. It rejects a higher-priority in-service vector, writes EOI once,
checks the test vector left ISR, then increments a delivered counter.
A spurious interrupt must not be acknowledged with EOI. Software INT 0xff
tests that dispatch policy; it is not evidence of an actual spurious APIC
event. An unrecognized interrupt retains the existing fatal diagnostic path.

### 5. Actual IPI test versus hosted model

The hosted register model tests xAPIC self-shorthand encoding and the
x2APIC self-IPI register, all supported LVT sizes, mask readback failure,
bounded ICR busy timeout, in-service ordering and EOI rejection. These
are simulated register behaviors, not hardware execution.

The real BSP self-test sends two separate IPIs. xAPIC writes the ICR self
shorthand after bounded delivery-status polling; x2APIC uses SELF_IPI MSR.
The CPU briefly executes STI, polls a volatile armed flag with PAUSE and
executes CLI before verifying counters. This gives a bounded test without
depending on a working hardware timer or an indefinite HLT. Each delivery
must travel through the real IDT stub and acknowledge its actual ISR bit.
A second delivery proves the first did not leave the vector stuck in service.
Interrupts remain disabled afterwards. Self-IPI can prove local IRQ delivery,
not external device routing, timer accuracy or multi-core communication.

Expected ordered serial evidence:

    SNAROS P23 LEGACY PIC MASKED
    SNAROS P23 APIC MODE 0x...
    SNAROS P23 APIC ID 0x...
    SNAROS P23 APIC VERSION 0x...
    SNAROS P23 LOCAL APIC CONFIG OK
    SNAROS P23 SPURIOUS NO EOI OK
    SNAROS P23 SELF IPI COUNT 0x0000000000000002
    SNAROS P23 REAL IRQ EOI OK
    PHASE 23 LOCAL APIC PASS

The log parser requires a valid mode, ID and LVT version, exactly two
deliveries and the preceding Phase 22 proofs. Fatal CPU test variants 1–4
still fail at their original checkpoints before heap/APIC initialization.

## Combined build, acceptance and next work

From the repository root (WSL):

    bash /mnt/c/Users/pc/Downloads/snarOS-Phase-22-23-apply.sh --check
    bash /mnt/c/Users/pc/Downloads/snarOS-Phase-22-23-apply.sh
    make rebuild
    make regression

The installer checks exact normalized Phase 21 active source hashes, requires
clean scoped sources and backs up replaced files before writing any changes.
No i686 files are included in the payload. The CI pipeline remains one
x86-64 job. It runs prior Phase 18–21 checks, new hosted and binary audits,
normal OVMF boots at 128 MiB and 512 MiB, and four diagnostic fatal variants.

Only the full QEMU regression may print:

    PHASE 22 HEAP REGRESSION PASS
    PHASE 23 LOCAL APIC REGRESSION PASS

Preparation workspace evidence: strict compilation, linked binary audits,
hosted tests and mock installer validated. No QEMU/OVMF or FAT image tools
are available here, so actual CR3-backed heap growth, rollback and Local APIC
delivery must still pass on the developer's WSL and CI. No physical-hardware
support or x2APIC hardware behavior is claimed tested.

Current limits: 16 MiB retained kernel heap arena, 16-byte alignment,
single bootstrap CPU, IF=0 allocator, first-fit linear validation, no
heap shrink/physical frame reclamation after ordinary free; Local APIC
foundation only, no ACPI tables, I/O APIC route configuration, HPET,
timer interrupt service, SMP startup or user interrupt ABI. Next milestone
should discover ACPI RSDP/XSDT/MADT and configure I/O APIC routing safely;
timer driver and scheduler port follow from these dependencies.

Architectural reference: Intel 64 and IA-32 Architectures Software
Developer's Manual, volume 3, advanced programmable interrupt controller
(chapters on APIC version, LVT, SVR, ICR, ISR, EOI and x2APIC):
https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html
