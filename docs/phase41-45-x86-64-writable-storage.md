# snarOS — Phase 41–45: Writable storage, file descriptors and persistence

## Status and scope

This release extends the existing x86-64 UEFI-only Phase 40 product. The
historical i686 path is unchanged. The Phase 40 kernel already discovered
a modern VirtIO PCI block function, mapped PCI capabilities, issued
read-only split-ring requests, mounted a FAT32 superfloppy, and loaded
static ELF64 programs from disk into Ring 3 private address spaces. It
could not create or edit persistent files.

This development batch adds a narrowly scoped writable filesystem
prototype. It does **not** make snarOS a general-purpose, production-ready
filesystem or a safe tool for arbitrary removable media. Use only the
generated dedicated virtual data disk. No physical disk, Windows
partition, production data, Secure Boot, or real hardware storage
controller is supported by this change.

| Phase | Implementation | Evidence |
|---|---|---|
| 41 | GPT and MBR partition discovery | Strict compilation, GPT CRC and MBR bounds host tests; OVMF runtime pending |
| 42 | VirtIO sector write + flush | Actual descriptor construction and completion validation; device operation pending QEMU |
| 43 | FAT32 creation, replacement, deletion, empty directories | Hosted actual-image mutation, remount, failure handling, limits and mirror checks |
| 44 | Ring 3 file descriptor syscalls and user-copy checks | Hosted descriptor API, actual page-table copy tests, standalone FSTEST ELF audit; actual Ring 3 disk syscall pending QEMU |
| 45 | Working directory, filesystem shell and persistent virtual data disk | Hosted path normalization and persistent image safeguards; live shell and two-boot regression pending QEMU |

## Architecture

```text
     read-only UEFI boot image              writable data-disk image
            BOOTX64.EFI                      GPT -> FAT32 partition
                  |                                      |
             kernel64                    modern PCI VirtIO-blk function
                  |                                      |
       kernel shell / Ring 3             split ring + DMA + MMIO
                  |                                      |
       VFS canonical paths <--- FAT32 <--- bounded block read/write/flush
                  |
         read snapshots / staged write descriptors
```

Ownership: only the modern-only dedicated data device is selected. Firmware
boot media remains read-only; its transitional VirtIO function is not
selected by the existing Phase 36–40 discovery mechanism. The kernel is
single-BSP. Shell code executes one command at a time and waits for each
user process. File syscalls execute with interrupts disabled, using the
kernel page-table root for device/heap operations, then restore the process
root. This is not a scalable asynchronous storage or SMP synchronization
architecture.

## Phase 41 — Partition format and discovery

### Why

File systems describe logical volumes, not necessarily a disk starting at
LBA 0. Before reading a FAT boot sector we need to locate a partition and
check that all reads/writes remain inside it.

### Files

- `arch/x86_64/storage/partition64.c`
- `arch/x86_64/include/storage64.h`
- `arch/x86_64/storage/vfs64.c`
- `scripts/phase41-45-image.py`

`partition64_find()` returns 1 with an accepted partition, 0 for a valid
signature with no MBR partition entries (legacy whole-volume fixture),
or -1 for invalid or unsupported layout. The output contains first LBA,
sector count and type (1 MBR, 2 GPT). For MBR we accept a single FAT32
primary partition of type 0x0B/0x0C, check disk bounds and overlap between
the four entries, reject extended partitions and ambiguous/hybrid maps.

GPT uses a protective MBR (type 0xEE). Both headers must have the EFI PART
signature, version 1, valid size/current and alternate LBAs, disk GUID,
usable range, entry-array placement, and correct header CRC32. Both arrays
must match in content and their CRCs; entries must be 128 bytes and the
table is bounded to at most 128 entries. All used partition ranges are
validated for overlaps. We select exactly one Microsoft Basic Data
partition (not an ESP or arbitrary GPT type), reject its read-only
attribute, and pass the range to the FAT layer. No silent superfloppy
fallback after malformed or unsupported partition data.

The build makes a 64 MiB FAT32 source fixture and wraps it with GPT:
protective MBR at 0, primary header at 1, primary array from 2, FAT32
partition at LBA 2048, and backup entries/header at the end. The FAT BPB
hidden-sector field is updated in both boot copies. The fixture is
deterministic: GUIDs and volume ID are static, not unique device identities.
No host partition commands or elevated access are needed. GPT support is
deliberately constrained; there is no full UEFI/GPT repair or partitioner.

## Phase 42 — Writable block layer

### Why

The old virtqueue only supported VIRTIO_BLK_T_IN. Changing a FAT sector
requires VIRTIO_BLK_T_OUT and stable ordering requires VIRTIO_BLK_T_FLUSH.

`block64` now has optional write and flush callbacks in addition to read,
capacity and device context. `block64_write()` validates non-null input,
count 1..128 and overflow-safe LBA range, then issues single-sector
requests. A writable volume requires both callbacks. No write to a
read-only or flush-incapable device is exposed.

Modern VirtIO feature negotiation requires VERSION_1. We respect the RO
feature and require FLUSH for write permission. Queue depth remains eight
with exactly one in-flight transaction. The request uses the shared
DMA header, data and status bytes:

| Operation | Type | Header | Data | Status | Expected used length |
|---|---:|---|---|---|---:|
| Read | 0 | device reads 16 B | device writes 512 B | device writes 1 B | 513 |
| Write | 1 | device reads 16 B | device reads 512 B | device writes 1 B | 1 |
| Flush | 4 | device reads 16 B | none | device writes 1 B | 1 |

OUT copies source bytes into DMA before publishing the available index.
FLUSH sets sector zero and connects header directly to status. Full
barriers precede notification and completion examination. Validation
rejects duplicate requests, wrong descriptor head, used length, status
and index; sequence wrap uses uint16_t. Polling has a bounded spin
limit; on failure the driver disables itself, resets status and disables
PCI bus mastering. DMA backing is intentionally retained on failure
rather than recycled while hardware might still reference it.

Live callbacks are formed with RIP-relative LEA, not link-time absolute
addresses, because the kernel is loaded at a nonzero firmware-chosen
address with no general relocation pass. The binary audit checks this.

Limitations: one device and one request, synchronous polling, no scatter/
gather, interrupt-driven multi-queue I/O, discard, writeback cache policy
negotiation, hardware controller recovery, AHCI, NVMe or USB storage.
No actual physical-disk access is provided.

## Phase 43 — FAT32 mutation

### Writable-volume policy

We intentionally restrict writes to a **partitioned** snarOS-created data
fixture: OEM label SNAROS, expected volume serial 0x534e4152, 512-byte
sectors, one sector per cluster, two mirrored FAT copies, expected FSInfo
and backup positions, valid BPB/FAT geometry and initially clean/hard-error
bits. Both FSInfo copies use unknown free-count/next-free values. The
mount checks the first FAT sector mirror and both FSInfo structures.
Every FAT sector touched by allocation/free is compared against its
mirror before mutation. A read-only transport, raw Phase 40 fixture,
unclean FAT, divergent first FAT sector, or unsupported layout mounts
read-only if the existing read geometry is still valid. An OEM string is
not authentication: this is not a corruption-resistant arbitrary-media
mount or full filesystem checker.

### Core structures

- `struct fat64`: partition range, active FAT LBA, data LBA, cluster count,
  FAT sector count, root cluster, sectors per cluster, writable state.
- `struct slot`: directory sector LBA, byte offset, old short entry and
  parent cluster. Existing entries and empty/deleted slots are distinguished.
- FAT entries use 28 low bits; upper reserved nibble is preserved.
- FAT entry 1 bit 27 is clean-shutdown; bit 26 is hard-error status.
- Files are capped at 64 KiB (128 one-sector clusters). Chains undergo
  bounded validation with cycle detection. The root and all directory
  operations use bounded directory-chain traversal.
- Names are ASCII 8.3, A-Z, digits, hyphen and underscore, case-insensitive.
  Long filenames, Unicode and quoted shell paths are not supported.
- New directories are one cluster and contain dot/dotdot records, with
  dotdot cluster 0 when the parent is the FAT32 root. Deletion requires
  an empty, one-cluster directory.
- Directory growth is not implemented. Keep the end sentinel; in a fresh
  one-sector subdirectory, 13 ordinary entries fit after dot/dotdot.
  Deleted slots are reused.
- The demo files README.TXT, DOCS/CHAIN.TXT, DOCS/EMPTY.TXT,
  BIN/HELLO.ELF and BIN/FSTEST.ELF have FAT read-only file attributes to
  preserve boot and regression examples. New user files are writable.

### Copy-on-write replacement and durability ordering

```text
validate path + entry + old chain + free clusters (no writes)
  -> clear FAT clean bit in both mirrors; FLUSH
  -> write the full new data clusters (zero padding)
  -> link new FAT chain in both mirrors; FLUSH
  -> publish new short directory entry; FLUSH
  -> release previous chain in both mirrors; FLUSH
  -> restore clean bit in both mirrors; FLUSH
```

Deletion marks the directory record deleted and flushes before releasing
its old chain. Creating an empty file uses cluster 0. Replacement never
reuses an old allocated cluster as new data before publication. This
reduces the risk of destroying the previous version before new data is
written. A failed write or failed flush prevents success and locks out
further mutations in that mounted session. Dirty or first-sector
mismatched FAT copies on next boot cause read-only mounting. The storage
backend can also quarantine itself entirely.

This is NOT an atomic transaction, journal or guarantee against power
loss. Interruption may leak allocated clusters, leave divergent mirrors,
or leave a directory record partially updated. Repair/recovery and a
complete cross-link/ownership checker are future work. The code assumes
a structurally valid snarOS-generated disk with no concurrent external
writer. Do not edit the same image from Windows/Linux while QEMU runs.
No automatic repair is attempted. Preserve a copy of a damaged disk
before inspection; never replace it silently.

## Phase 44 — File descriptor syscall ABI

### Why

A Ring 3 task cannot access device MMIO or kernel memory directly.
The user program must request file operations via the existing
`int 0x80` gate. This is a custom ABI, not Linux or POSIX compatibility.

Existing #1 console write, #2 exit, #3 yield, #4 pid and #5 ticks are
unchanged. Registers are 64-bit. System call number is RAX; return
value is RAX; arguments use RDI, RSI, RDX.

| RAX | API | RDI | RSI | RDX | Success |
|---:|---|---|---|---|---|
| 6 | open | user path pointer | byte count, 1..120 | 0 read snapshot, 1 staged create/truncate | FD 3..6 |
| 7 | read | FD | writable user destination | byte count, 0..256 | copied bytes; 0 EOF |
| 8 | file_write | FD | readable user source | byte count, 0..256 | staged bytes |
| 9 | close | FD | unused | unused | 0; write handles commit on close |
| 10 | seek | FD | absolute byte offset | unused | resulting position |

Paths are absolute in this ABI. A process has four descriptors. Reads
load a bounded private kernel buffer representing a snapshot at open.
Writes use a private buffer capped at 64 KiB. Seeking cannot move beyond
the current size; no sparse file support. Write handles commit only on
successful close. Open can succeed for a path whose final mutation fails:
applications must check close. There can be only one staged writer to a
given normalized path across tasks. File descriptors are indexed by
task ID and cannot be used by unrelated tasks. Reaping a task closes
read snapshots and discards uncommitted staged writes, including faults.

Return values are negative error numbers: -2 missing path, -5 I/O/commit
failure, -9 invalid descriptor/mode, -12 no memory, -14 invalid user
pointer, -16 writer busy, -21 directory, -22 invalid argument, -24
descriptor limit, -27 oversized file, -30 read-only volume; -38 unknown
syscall. Zero-byte reads/writes do not access user buffers.

`user64_copy_to()` validates every destination byte's page-table entry
before copying through supervisor physical aliases. User, present and
writable bits must be set. Instruction/readonly segments, unmapped
guards and ranges outside the user window are rejected. Copies are
bounded to 256 bytes. Cursor advancement happens only after successful
copy. The existing copy_from path remains in use for user sources.
No direct dereference of a user virtual address occurs inside file I/O.

The ISR enters with IF clear; file syscalls switch CR3 to the kernel
root, perform bounded VFS work and restore the user root before IRETQ.
This is necessary because kernel heap expansion and device operations
expect the kernel root. All the resource cleanup happens under kernel
root via task reaping. No per-user filesystem credentials, permission
model, durable per-process cwd, mmap, shared handles or asynchronous
system calls are implemented.

The original `user/fstest.S` standalone test opens README, rejects a
read into its executable code, reads and verifies the 23 bytes, seeks and
closes, stages FDTEST.TXT, rejects an invalid source pointer, commits,
reopens, checks contents and EOF, and leaves DISCARD.TXT uncommitted to
test reaper behavior. Expected exit status is 43; failure status 44.
The syscall success message is `Filesystem syscalls OK`.

## Phase 45 — VFS navigation and persistent virtual disk

### Shell operations

The shell maintains a canonical absolute current directory. `vfs64_resolve`
lexically normalizes absolute/relative short-name paths, collapses repeated
slashes and dot, resolves dotdot without leaving root, uppercases names,
and limits paths to 120 bytes/eight components. This is lexical
normalization, not complete POSIX traversal semantics; the low-level
strict FAT lookup still requires canonical absolute paths. Shell
`cd` checks that the resolved target is a directory.

| Command | Purpose |
|---|---|
| disk | Show detected PCI count, capacity, read/write mode and mount |
| pwd | Print current directory |
| cd path | Change current directory; no argument -> root |
| ls [path] | List current or specified directory |
| cat path | Print up to 4096 bytes as plain text |
| stat path | File size or directory |
| mkdir path | Create empty directory |
| rmdir path | Delete empty directory (cannot remove current directory or an ancestor) |
| touch path | Create empty file if absent (does not maintain timestamps) |
| write path text | Create or replace file with literal text |
| append path text | Append literal text, preserving existing contents |
| rm path | Delete regular writable file |
| run path | Load executable ELF64 from a relative/absolute path |
| run hello | Existing embedded demo |
| version | snarOS x86-64 UEFI - phase 45 |

The write/append commands do not automatically append a newline.
Shell line size is 127 characters; complex quoting, redirection, shell
variables and a file editor are future work. An operation prints
`Saved.` only upon confirmed success; absent paths report useful errors.

### Data image lifecycle

- `build/x86_64/snarOS-uefi.img` — immutable firmware boot image copied to
  a temporary path and attached read-only.
- `build/x86_64/snarOS-data-raw.img` — whole-volume fixture used by earlier
  host tests.
- `build/x86_64/snarOS-data.img` — generated GPT data template; rebuilt by
  make.
- `data/snarOS-disk.img` — interactive persistent data image. Created
  once from the template; future `make run` uses exactly this path and
  does NOT overwrite it. It lives outside build, surviving make rebuild.
  The launcher rejects symlink/incorrect regular-file type, unexpected
  size or mismatched GPT disk GUID. Keep this image out of Git (existing
  *.img ignore rule) and back it up only when QEMU has stopped.
- Regression uses its OWN temporary writable copy on the Linux filesystem,
  never the interactive disk. First OVMF boot uses 128 MiB RAM, issues
  real QMP keyboard commands, creates and updates text, creates/removes
  files and directories, runs Ring 3 FSTEST and verifies the discarded
  file is absent. After QEMU exits, a new 512 MiB OVMF instance opens the
  SAME temporary disk and verifies contents and deletion state. Only
  after both boots and earlier fault variants succeed does the final
  phase 41–45 marker appear. Neither test writes a physical host disk.

The fixture's static data is intended for development, not personal files.
Do not delete the persistent disk as part of routine rebuilds. Future
releases that change the initial filesystem will need a migration strategy;
an already-created disk is not automatically replaced.

## Implementation and verification chronology

1. Introduce block callbacks and extend the modern VirtIO split ring.
2. Implement primary and backup GPT, MBR detection and bounded partition
   mounts. Create a GPT disk from the existing FAT template.
3. Add mirrored FAT update helpers, COW publication, directory records,
   dirty-bit / flush ordering and fail-stop writes.
4. Add canonical path resolution and shell commands.
5. Add bounded user-copy-to logic and staged descriptor table, kernel-root
   transition, task cleanup and FSTEST standalone ELF.
6. Update normal/host/fault test scripts and GitHub CI artifact names.
7. Run strict freestanding compile, link and binary audits, hosted
   regression tests and the installer preflight in an isolated project.
8. User-side QEMU and CI: still required before claiming Phase 45 complete.

Observed checks during preparation:

- No new compiler warnings/errors in normal strict build.
- Existing Phase 18–40 host regressions passed.
- GPT CRC corruption (primary table/backup header), MBR range corruption,
  block boundary and descriptor used-length tests passed.
- Multicluster read/write, copy-on-write chain replacement, directory and
  size limits, empty file, create/delete/remount and mirrored FAT tests passed.
- Descriptor ownership, missing/invalid pointers, seek, EOF, reaping and
  snapshot/staged write tests passed.
- Actual hosted user-page copy checks verify read-only code/guard rejection,
  no partial copy beyond user top, and read/write across a page boundary.
- Injected write and flush failures and mirror divergence disable mutation;
  there is no automatic crash recovery.
- Persistent launcher tests verify existing file preservation and symlink refusal.

**Environment limitation:** QEMU/OVMF and boot-image tools are not installed
in the package-preparation environment. Binary/host tests are not evidence
of actual hardware I/O or a successful Ring 3 disk syscall. Runtime and CI
verification must be performed in the user's WSL/GitHub runner. Do not
claim full Phase 45 regression until that output is observed.

## User-side acceptance procedure

Close QEMU. In WSL Ubuntu, repository root:

```bash
bash "/mnt/c/Users/pc/Downloads/snarOS-Phase-41-45-apply.sh" --check
bash "/mnt/c/Users/pc/Downloads/snarOS-Phase-41-45-apply.sh"
make rebuild
make regression
```

Expected final marker (only after all previous boot and fatal tests):

```text
PHASE 41-45 WRITABLE STORAGE REGRESSION PASS
```

Then `make run` and type, in the guest, a new folder name on the first run:

```text
disk
mkdir work
cd work
pwd
write note.txt hello
append note.txt world
cat note.txt
touch temp.txt
rm temp.txt
ls
cd ..
run /bin/fstest.elf
cat /fdtest.txt
```

Expect writable mode, /WORK, Saved. messages, helloworld, no TEMP.TXT,
Filesystem syscalls OK, Process exit: 43, fd persistence proof. Close
QEMU; run `make run` again, then `cat /work/note.txt` and
`cat /fdtest.txt`; both should be intact. `stat /discard.txt` should
say Path not found.

If `--check` fails, inspect the source difference and do not bypass
preflight. The installer keeps a backup outside the project and neither
builds nor deletes persistent data. If runtime fails, save serial and QEMU
logs and the build output. Dirty/read-only data failures require diagnosis,
not deletion of the existing disk. Commit only after testing shows expected
behavior; push from Git Bash using the already working Git Credential
Manager method. Before committing, ensure `data/*.img` and build images
are untracked/ignored.

## Next milestones

Future work should cover a complete filesystem consistency checker and
crash recovery, durable metadata and timestamps, multi-cluster directory
extension, long names, storage locking and queued/asynchronous I/O, block
cache, general filesystem permissions, richer fd and directory syscalls,
user-space utilities and a C runtime. Disk encryption, reliable updates,
storage drivers for real hardware, and filesystem security review must
precede production use.
