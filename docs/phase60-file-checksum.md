# Phase 60 — File integrity checksum

`crc32 /readme.txt` prints the eight-digit IEEE CRC-32 of the exact file bytes. Like Phase 59, it uses a bounded read-only VFS snapshot (64 KiB limit), supports empty files, and rejects directory or missing paths. It can detect accidental changes, but CRC-32 is not cryptographic authentication or a security hash.

The hosted tests use a standard known vector, empty-file checksum, changed input and rejected paths. The QEMU runner now includes a guest command check for both wc and crc32.
