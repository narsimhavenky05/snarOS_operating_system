# Phase 61 — Bounded FAT32 and VFS range reads

The kernel now exposes `fat64_read_range` and `vfs64_read_range` for exact byte ranges of regular files. The existing whole-file API delegates to the range reader without changing its contract. Reads validate the exact FAT chain (including its end and cycle detection) before copying any data; they then fetch only data sectors overlapping the requested range. The existing 64 KiB file limit remains in force.

Offsets and byte counts are checked using subtraction to prevent overflow. A zero-byte read at EOF succeeds for a valid file; directories, out-of-range reads, null nonempty buffers and corrupt chains fail. A device I/O error may leave a partial destination; callers must discard the result on failure. This phase does not alter the existing snapshot semantics of open file descriptors or add a new userspace syscall.

The boot self-test exercises an unaligned range spanning fragmented sectors. Hosted tests use actual FAT32 fixtures to verify randomized ranges, sentinel bytes, unexpected I/O, EOF, and corrupt chains. The QEMU log checker requires the Phase 61 success marker.
