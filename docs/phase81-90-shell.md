# snarOS • Shell streams and Ring 3 jobs

Baseline is Phase 80, merged PR #5 (359f93b). This local installer does not push, commit or edit the persistent guest disk.

## Install from WSL

```bash
cd /mnt/c/Projects/snarOS
git switch main && git pull --ff-only origin main && git switch -c phase-81-90
s="/mnt/c/Users/pc/Downloads/snarOS-Phase-81-90-apply.sh"
bash "$s" --check && bash "$s" && make rebuild && make regression
```

Stop on errors. The preflight checks paths and file hashes. The installer records the previous commit, originals and a manifest under your WSL home directory. For manual rollback, review any later edits first. Restore the replaced files from the backup and remove only the new files listed in manifest.json. Use git status and git diff to review before staging.

## Guest walkthrough

After regression, run make run. Type the following in the snarOS guest. Job examples assume the printed ID is 2. Substitute the actual ID if different.

| Phase | Command | Expected result |
|---|---|---|
| 81 | `echo stream \| upper` | STREAM |
| 82 | `echo a b \| upper \| wc` | 1 2 4, meaning lines, words and bytes |
| 83 | `wc < /readme.txt` | 1 3 23 on the sample disk |
| 84 | `test a eq b; status` | false then 1 |
| 85 | `test a eq a && echo yes` | true then yes |
| 86 | `run /bin/hello.elf &` | Job 2 launched |
| 87 | `jobs` and `ps` | Job state and task types |
| 88 | `wait 2`, then `start /bin/hello.elf`, then `kill 2` | First job exits 42. Second is stopped at creation and terminated. |
| 89 | `start /bin/hello.elf`, then `fg 2` | Resume, print buffered output, exit 42 and free the slot |
| 90 | Use the commands below | Check the complete input, filter and success path |

```text
echo stream | upper
echo a b | upper | wc
test a eq b || echo fallback
cat < /readme.txt | grep storage | wc && echo verified
echo $?
```

Expected last three output lines are 1 3 23, verified and 0. To exercise stop on a runnable job, use a sufficiently long-running compute program. hello.elf can finish before the next keystroke. Use start to create a paused job deterministically.

## Scope and limits

- shell55.c validates operators before dispatch. Quoted or escaped operators remain text. A line has at most 127 bytes and eight command groups. Logical AND and OR short-circuit from left to right. A semicolon starts another command. Scripts retain their restricted command list. Job control is interactive only.
- flow90.inc runs up to four sequential stages using one heap buffer. Input is text up to 4096 bytes. Sources are echo, pwd and cat FILE. With input redirection, the first command is a filter. Filters are cat, upper, lower, grep TEXT and wc. Non-display bytes except tab and newline are replaced with question marks. A failed filter stops the pipeline. Only final output can use > or >>. There are no concurrent process pipes or arbitrary ELF standard streams.
- status and $? reflect the last command. Zero means success. The test command returns 1 on false. A syntax failure returns 2 and an unknown command returns 127. Ring 3 returns its program exit code, so hello.elf returning 42 is expected and triggers OR. Some older diagnostics still only print an error. Avoid relying on status alone for destructive operations.
- jobs90.inc tracks jobs by task slot, with up to six user slots shared with foreground programs. run PATH & launches immediately. start PATH creates a stopped job. stop ID pauses a ready job. bg ID resumes it. wait ID collects a running or completed job. fg ID also resumes a stopped job. kill ID terminates and collects a ready or stopped job. Completed jobs need wait or fg. IDs are reused, so check jobs before acting.
- task64.c changes task state with interrupts disabled. Only shell-owned Ring 3 jobs are eligible. Each has a 200-dispatch budget charged on timer preemption or voluntary yield. user64.c buffers the first 1024 bytes of display output until collection, with a truncation notice. File descriptor calls return -1 for these jobs to prevent concurrent filesystem mutation. Use foreground run for filesystem programs.
- Hosted tests use the actual test FAT32 image and a mock launch interface. A separate test exercises the scheduler state changes with interrupts stubbed. make regression must verify live QEMU input, user execution, cleanup and both serial logs before reporting Phase 90. Inspect build/x86_64/host-41-45.log and the serial-128M.log and serial-512M.log in that directory if it fails.
