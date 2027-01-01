# snarOS x86-64 • Phases 63–70

Start from merged Phase 62.1. From the repository root in WSL run the following with the downloaded file outside the checkout.

```bash
git switch main && git pull --ff-only origin main && git switch -c phase-63-70
s="/mnt/c/Users/pc/Downloads/snarOS-Phase-63-70-apply.sh"
bash "$s" --check && bash "$s" && make rebuild && make regression
```

The script verifies the files it depends on, saves original files and the baseline commit in a new home directory backup, and applies the batch locally. It leaves Git staging, commits, the data disk and project notes alone. Stop on a mismatch and inspect git status. The backup includes a list of newly created files for manual rollback. Restore originals only after checking for later edits.

## Try in the guest

Run `make run` after regression. These commands use the sample FAT32 volume.

| Phase | Command | Expected behavior |
|---|---|---|
| 63 | `wc /docs/chain.txt` | 0 newline bytes, 1 word, 1301 bytes. Also try cat and crc32 on this file. |
| 64 | `head 1 /readme.txt` | First line, snarOS storage online. |
| 65 | `tail 1 /readme.txt` | Last line, even when the file ends in a newline. |
| 66 | `grep storage /readme.txt` | Print the matching line once. No output for a miss. |
| 67 | `cmp /readme.txt /docs/empty.txt` | Different at offset 0. Compare a file with itself for Identical. |
| 68 | `hexdump /readme.txt` | Offset 00000000 starts with 73 6e 61 72 4f 53. |
| 69 | `strings /readme.txt` | Show printable ASCII runs of at least four bytes. |
| 70 | `find / chain` | /DOCS/CHAIN.TXT on the sample volume. |

## How a read works

The shell dispatches in arch/x86_64/platform/shell64.c. fileops64.c resolves each path relative to the current directory. Each open stream owns a 1024-byte cache backed by Phase 61 VFS range reads. A read distinguishes an I/O failure from EOF and a zero byte. Counts and CRC use raw bytes. Interactive cat and line output replace non-printable bytes other than LF with a question mark and terminate a partial line for display.

Head and tail accept an optional decimal count from 0 to 65536 before the path, default 10. Tail walks backward to locate the first requested line and then prints forward. Grep builds a prefix table for one case-sensitive literal token, retains partial matches across refills and seeks back to print a hit without storing the line. Cmp advances two streams together and reports the first zero-based differing byte or length boundary. Hexdump emits 16 bytes per row. Strings holds four bytes until a printable run qualifies.

Find reuses the bounded directory walk in storage64.c. It matches an ASCII case-insensitive substring of a name and prints the path. Limits are 64 directories, depth 8 and 256 visited entries. Use a narrower start directory if truncated. Use simple space-free operands for multi-argument commands. No regex, pipes or new redirection operators are provided. The 64 KiB regular-file limit remains. Redirected cat and source retain their earlier 4 KiB limits.

## Verification

Run `make audit host-test` for binary and hosted checks. tests/phase63-70/file_checks.h uses a 64 KiB file, a pattern crossing offset 1024, a long line, empty input, binary bytes and negative cases. Run `make regression` for the full suite. scripts/phase63_70.py defines the QMP commands and expected serial output for both memory sizes. scripts/phase62-summary.py requires hosted evidence and both serial logs before printing the Phase 70 summary. On failure, inspect build/x86_64/host-41-45.log and serial-128M.log or serial-512M.log in the same directory. The final summary requires actual guest runs.

Review with `git status --short` and `git diff`. Stage only the changed files listed in the backup manifest.
