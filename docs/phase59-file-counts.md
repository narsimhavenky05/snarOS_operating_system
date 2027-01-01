# Phase 59 — File counts

`wc /readme.txt` reports newline count, whitespace-delimited word count and exact byte count through the mounted VFS. The command is read-only and accepts relative and absolute regular-file paths. It accepts up to the existing 64 KiB file limit, including empty files; non-ASCII bytes count as ordinary non-whitespace bytes. Missing files and directories produce errors.

Hosted tests use actual FAT32 files and verify empty, missing, directory and binary input, including allocation cleanup. A guest test checks the standard README count.
