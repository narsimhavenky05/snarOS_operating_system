# snarOS — Phase 18: x86-64 and UEFI Foundation

**Project owner:** Sargam Narsimha Rao  
**Baseline:** Phase 17 verified i686 reference; create the phase-17 checkpoint only after both local and GitHub CI verification.  
**Status:** Source implementation, native freestanding binary build, structural audit and hosted tests passed in the preparation workspace. Full OVMF runtime and disk-image acceptance are still required on WSL/CI.

## 1. Motivation and scope

Phase 17 separated the hardware-specific i686 code from general kernel code. Phase 18 adds a genuinely different build target, not a rename of the existing BIOS image. The 32-bit BIOS reference remains the default, and the new x86-64 image boots a new small kernel entry. The memory manager, interrupts, terminal, scheduler and synchronization from the existing kernel are not silently compiled into this new target. Porting their contracts is the work of subsequent phases.

| Component | i686 reference | Phase 18 x86-64 prototype |
| --- | --- | --- |
| Boot firmware | Legacy BIOS | UEFI x64 |
| Binary | 512-byte boot sector + stage 2 | PE32+ AMD64 EFI application |
| CPU mode | Protected mode, 32-bit | UEFI-provided long mode, 64-bit |
| Kernel image | Linked 32-bit ELF/raw binary | Separate freestanding ELF64, embedded unchanged in EFI application |
| Kernel load | Former fixed BIOS window | Firmware allocation with offset-based, position-independent image |
| Stack | Explicit legacy boot stack | New allocated 64 KiB stack |
| RAM discovery | E820 | UEFI memory descriptors, preserved at actual descriptor stride |
| Display | VGA terminal | Optional linear GOP framebuffer; green status stripe |
| Diagnostics | VGA and COM1 | COM1 serial + GOP stripe |
| Interrupts/scheduling | Phase 17 working path | Not ported; maskable interrupts disabled, kernel halts |
| Paging | i686 VMM | Retains firmware-provided identity mappings for this proof only |

The GNU native x86-64 compiler is used as a freestanding compiler, with no Linux runtime, libc, startup files, dynamic linker, or OS ABI dependency in the kernel. This does not require rebuilding the existing i686 cross compiler. CC64 and LD64 can be overridden, but the selected linker must support both ELF x86-64 and PE/COFF i386pep emulations. A dedicated x86_64-elf cross compiler can be integrated later without pretending that one has already been installed. The tested preparation compiler was GCC 14.2 / GNU binutils 2.44.

## 2. Boot architecture

```text
UEFI x64 firmware (OVMF)
    |
    | GPT disk -> FAT32 EFI System Partition
    | EFI/BOOT/BOOTX64.EFI (PE32+ application)
    v
efi_main (Microsoft x64 ABI)
    | check PE relocation probe and EFI ABI offsets
    | validate embedded independently-linked ELF64
    | AllocatePages: code, stack, handoff, memory map
    | copy PT_LOAD bytes, clear all image padding/BSS
    | capture current GOP mode, disable watchdog
    | GetMemoryMap + ExitBootServices (fresh key, bounded retry)
    v
handoff64 (System V AMD64 calling convention)
    | CLI; CLD; switch RSP to allocated aligned stack
    | RDI = boot64 pointer; jump to relocated ELF entry
    v
kernel64_entry -> kernel64_main
    | verify CR0.PE/PG, CR4.PAE, EFER.LMA
    | validate CPU flags, sections, stack, image location
    | validate boot ABI, map descriptor stride and loader allocations
    | print conventional RAM pages, draw GOP status stripe if supported
    v
PHASE 18 X86_64 UEFI BOOT PASS
    | CLI; HLT (does not return into firmware)
```

The UEFI firmware already executes 64-bit loader code in long mode. We verify hardware flags rather than writing a misleading real-mode transition. A later phase must establish our own GDT, IDT, page tables and fault path; retaining the firmware tables is a deliberately temporary handoff limitation. Maskable interrupts are disabled, but this is not a replacement for an exception/NMI-safe IDT.

## 3. New files and responsibility

| File | Responsibility |
| --- | --- |
| arch/x86_64/target.mk | Independent build variables, compile rules, ESP, audit, host-test, QEMU lanes |
| arch/x86_64/include/boot64.h | Versioned 128-byte handoff structure and 40-byte descriptor prefix |
| arch/x86_64/include/boot64_validate.h | Boot validation interface |
| arch/x86_64/include/elf64_load.h | Bounded ELF plan and load functions |
| arch/x86_64/include/serial64.h | Bounded polling UART output and halt primitive |
| arch/x86_64/uefi/efi.h | Minimal locally written UEFI table/protocol ABI declarations; compile-time offset checks |
| arch/x86_64/uefi/loader.c | Firmware entry, memory allocation, embedded ELF, GOP, exit and handoff |
| arch/x86_64/uefi/elf64_load.c | Static, restricted ELF64 loader |
| arch/x86_64/uefi/exit_boot.h/.c | Testable memory-map and ExitBootServices retry sequence |
| arch/x86_64/uefi/handoff.S | ABI/stack transfer and actual PE DIR64 relocation probe |
| arch/x86_64/uefi/embed.S | Embed the kernel ELF bytes, not a reconstructed approximation |
| arch/x86_64/kernel/entry.S | Independent 64-bit entry, SysV call and halt fallback |
| arch/x86_64/kernel/kernel64.c | Real hardware long-mode, data/BSS, stack, boot map and GOP validation |
| arch/x86_64/kernel/boot64_validate.c | Common validation with no privileged instructions |
| arch/x86_64/kernel/linker64.ld | RX and RW load regions, page-aligned, no runtime relocations |
| scripts/phase18-audit.py | Verify ELF64, PE32+ subsystem, relocation and embedded payload |
| scripts/phase18-image.sh | Standard GPT + FAT32 tools, fallback path and round-trip filesystem/image tests |
| scripts/phase18-host-test.sh | Compile and run hosted tests |
| scripts/phase18-qemu.py | Non-Secure-Boot OVMF runtime, serial markers and evidence |
| tests/phase18/test_boot64.c | Actual ELF payload/invalid images, EFI mock calls, descriptor and GOP bounds |
| Makefile | Dispatch to new target only when ARCH=x86_64 |
| .github/workflows/snaros-regression.yml | Retains i686 job; adds independent x86-64/UEFI lane |

## 4. Implementation decisions in depth

### 4.1 Separate target and binary formats

The old Makefile rules are kept within the i686 branch. The new target calls GNU GCC with -m64, -ffreestanding, -fpie, -mno-red-zone and -mgeneral-regs-only. It disables compiler-generated stack protector, unwind tables, builtins and loop-to-libc transformations. Linker flags do not include a hosted C runtime. The native linker emits a real ELF64 AMD64 executable, then independently a PE32+ AMD64 EFI application (EFI application subsystem 10). The distinction is important: UEFI loads the PE executable; our own loader interprets the ELF image.

The kernel ELF has a virtual address of zero and its program-header addresses are treated as offsets in the loader allocation, NOT as a request to map page zero. This is a deliberately restricted snarOS image format: PC-relative code and data; no dynamic sections, no runtime relocation sections, no imports, no arbitrary third-party executable loading. The ELF audit checks page boundaries, section type, image span, load permissions and entry inside the executable file-backed range. The PE audit compares the embedded bytes to the independently linked ELF and verifies the actual DIR64 relocation for the firmware entry pointer. We added that probe because a PE image with only relative references may otherwise have no usable relocation directory. The initial experimental link emitted an ignored .comment section below the image base; -fno-ident removes it in the final build.

ELF PT_LOAD R/E and R/W designations describe the intended layout. They are not yet applied as independent page protections: firmware mappings remain active, and the loader uses a single EfiLoaderCode allocation for the prototype kernel. Do not mistake a structural W^X check for enforced W^X. A new VMM must map segment permissions and NX explicitly.

### 4.2 UEFI and AMD64 ABI

UEFI x64 services follow the Microsoft x64 calling convention, whereas our freestanding compiler defaults to System V AMD64. Every firmware function pointer and efi_main use the explicit ms_abi declaration. Normal internal C calls use SysV. The handoff assembly receives entry in RDI, handoff pointer in RSI, stack top in RDX, then aligns RSP and passes the handoff pointer in RDI. It jumps to kernel64_entry, which calls the C kernel with the proper alignment. No EFI function or pointer is used in the kernel. Static assertions make the most important UEFI offsets explicit; hosted fake EFI calls exercise the same ABI on the host.

### 4.3 Loader range and allocation validation

The loader checks the ELF magic, class, endianness, type, machine, entry and bounded program header table. Segments require 4 KiB alignment, filesz <= memsz, in-file byte range, bounded memory span, correct architecture-specific offset contract, and no overlapping allocated pages. It rejects dynamic or unsupported segments. All image storage is zeroed before copying PT_LOAD bytes, so BSS and alignment padding are initialized. The kernel verifies a deliberately initialized data variable and an initially zero BSS variable at runtime.

AllocateAnyPages avoids assuming one arbitrary fixed load address is free. The prototype only accepts allocated ranges in the lower canonical identity range. Code, stack, boot structure and raw map each have an explicit allocation. Before the first attempted ExitBootServices, an allocation failure releases already allocated pages. After an attempted shutdown, the loader does not invoke arbitrary services; it reports via direct UART and halts on failure.

### 4.4 Memory-map handoff

GetMemoryMap returns byte size, key, descriptor stride and descriptor version, not a compile-time array of exactly 40-byte records. The boot map is a bounded 256 KiB buffer and the descriptor prefix is defined in the handoff header. The loader acquires a fresh map immediately before ExitBootServices, with no printing or allocation between these calls. EFI_INVALID_PARAMETER triggers a maximum of eight fresh key attempts. Unknown descriptor versions/invalid stride or insufficient capacity fail closed. The fixed bound is a conscious limit for this prototype, not a universal firmware guarantee.

The kernel validates total map size, descriptor stride and version, page alignment and range arithmetic. It verifies the allocated image is covered by LoaderCode descriptors and the stack, handoff and map buffer by LoaderData. Conventional-page counts are diagnostic only. Boot-service or loader pages are not reclaimed, and runtime-services regions are not remapped. No physical allocator is available in the 64-bit target yet.

### 4.5 Graphics and diagnostics

LocateProtocol queries the currently active Graphics Output Protocol mode. No new mode is forced. The supported formats are the standard 32-bit byte layouts RGBX and BGRX. Pixel BitMask and BltOnly are deliberately skipped, as are invalid geometry/stride/size combinations. The kernel fills visible pixels using the actual stride and draws a green stripe on a dark field. This is a framebuffer proof, not a terminal. Serial COM1 records independent milestones; polling is bounded to avoid waiting indefinitely for a missing UART. The OVMF test requires a successful GOP draw, not just a fallback serial boot. Other firmware without compatible GOP may still pass the basic kernel serial boot but will not pass this specified graphics acceptance.

### 4.6 GPT image

Standard dosfstools, mtools and gdisk utilities create a 64 MiB FAT32 EFI System Partition inside an 80 MiB GPT raw disk image. The ESP starts at LBA 2048. Its UEFI fallback path is EFI/BOOT/BOOTX64.EFI. The image script reads the file back from FAT, compares bytes, runs fsck.fat, verifies GPT and round-trips the whole partition. It creates temporary files and publishes the disk image only after validation. No privileged raw disk writes or physical hardware installation are performed.

### 4.7 CI and legacy protection

The x86-64 job builds in build/x86_64 and runs OVMF smoke tests at 128 MiB and 512 MiB. It requires ordered serial proofs of actual firmware entry, ELF load, ExitBootServices, kernel entry, long mode, own stack/sections, memory map, GOP and final marker. It compares reported conventional-memory pages between different RAM sizes. It only reports pass after both runs. A private copy of OVMF variables is made per boot; installed firmware stays untouched. The original i686 job remains, including the Phase 16/17 regression gates. Existing BIOS -m32 build outputs and sources are not migrated to x64 in this phase. Note that legacy make clean deletes build/, including nested x64 artifacts; the x64 clean target only deletes its selected build directory.

## 5. Installation procedure

On WSL from /mnt/c/Projects/snarOS. Phase 17 must be committed and its GitHub Actions green. If phase-17 tag is absent, create it only at that verified checkpoint:

```bash
git tag --list phase-17
git tag -a phase-17 -m "Phase 17 verified architecture abstraction"
```

Install necessary free Ubuntu packages:

```bash
sudo apt-get update
sudo apt-get install -y gcc binutils qemu-system-x86 ovmf dosfstools mtools gdisk python3
```

Check and install from the downloaded apply script:

```bash
bash "/mnt/c/Users/pc/Downloads/snarOS-Phase-18-apply.sh" --check
bash "/mnt/c/Users/pc/Downloads/snarOS-Phase-18-apply.sh"
```

The installer checks the Phase 17 tag, source hashes and clean core paths, backs up changed originals, and refuses to overwrite conflicting new paths. Do not disable preflight if your actual source differs; send the reported path for review. Source ZIP is an overlay for code review, not a substitute for this installer.

```bash
make ARCH=x86_64 rebuild
make ARCH=x86_64 info
make ARCH=x86_64 regression
make ARCH=x86_64 run
```

Expected regression markers:
- PHASE 18 BINARY AUDIT PASS
- PHASE 18 GPT/FAT32 IMAGE PASS
- PHASE 18 HOST TEST PASS
- PASS: OVMF boot 128M
- PASS: OVMF boot 512M
- PHASE 18 UEFI REGRESSION PASS

The last manual command opens a QEMU window with a green stripe. There is no keyboard-driven terminal in the new x64 kernel at this phase. Close the QEMU window and inspect:
```bash
cat build/x86_64/serial-256M.log
```
Expected last serial line: PHASE 18 X86_64 UEFI BOOT PASS.

If automatic OVMF discovery fails, set OVMF_CODE and OVMF_VARS to the matching non-Secure-Boot pair installed on your machine. Do not mix 2 MiB/4 MiB firmware variants. The script does not overwrite installed firmware variables. If QEMU fails, share serial-128M.log and qemu-128M.log (or the failing RAM variant); do not commit merely because compilation succeeded.

Run the old regression in its own target:
```bash
make ARCH=i686 regression
```
Expected Phase 17 and Phase 16 pass markers. After all tests and review, stage only the phase paths:
```bash
git add Makefile arch/x86_64/ scripts/phase18-* tests/phase18/ docs/phase18-x86-64-uefi.md .github/workflows/snaros-regression.yml
git commit -m "feat: add independent x86-64 UEFI boot foundation"
```
Push using Windows Git Bash (not WSL, where Windows credential manager is unavailable):
```bash
git -c credential.helper= -c credential.helper=manager push origin main
```
Wait for both CI jobs green, then create and push the phase-18 tag. Keep both targets working.

## 6. Preparation evidence and limits

In the preparation workspace the new x64 C and assembly sources were actually compiled and linked by GCC and binutils, not replaced with stand-ins. Binary audit passed, including the PE relocation record and identical embedded ELF. Hosted cases exercised the actual ELF load, file-backed bytes, zero fill, bad architecture, truncation, invalid entry, out-of-range segments, RWX and overlapping pages, Microsoft ABI mock firmware calls, retries, exhaustion, bad map format, ownership coverage and framebuffer bounds. Previous Phase 17 architecture check and i686 hosted regressions passed. The repeated kernel and EFI binary builds compared byte-for-byte identical in the same toolchain. Actual NASM, QEMU, OVMF, mkfs.fat, mtools and gdisk were unavailable in this workspace; actual image construction, firmware execution, live GOP, and i686 hardware regressions must pass on the user's WSL/CI. No claim of hardware/runtime success is made until those gates pass.

Not included: a UEFI installer for physical machines, Secure Boot signing, verified boot, own GDT/IDT, APIC, FPU state management, multicore, own page tables, PMM, heap, keyboard, terminal, drivers, scheduler, user-space, 64-bit security policy, ACPI discovery or UEFI runtime services. The new x64 target halts after the proof. It is not snarOS v1.0 yet.

## 7. Acceptance criteria and next milestone

1. Check preflight passes; only planned source paths change.
2. Strict x64 C/assembly link and structural audit pass.
3. GPT and FAT checks pass.
4. Hosted ELF/ABI/map tests pass.
5. Actual OVMF boots at two RAM configurations, serial proof in order and GOP draw observed.
6. i686 reference gates still pass.
7. Both GitHub CI lanes green; tag verified checkpoint.

Next is the 64-bit CPU foundations: own GDT and IDT, controlled exception handling, interrupt frame ABI and boot-time CPU state. Subsequent memory-management work must establish our own page tables and permissions before allocating/reclaiming firmware memory or adding user execution. Port scheduler, timer and keyboard only after their required interrupts and memory management exist.

## 8. Primary technical reference

UEFI Forum, UEFI Specification 2.10, Boot Services, especially GetMemoryMap, AllocatePages, and ExitBootServices:
https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html

The reference defines ownership of the firmware memory map, the key invalidation/retry behavior and the prohibition on using boot services after successful exit. This implementation is original code using the documented interfaces; it does not include EDK II source.
