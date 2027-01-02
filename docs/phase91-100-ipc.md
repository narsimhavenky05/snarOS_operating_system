# snarOS • Ring 3 pipelines and process ownership

The installer targets merged Phase 90, commit fb817b0. These changes extend the x86-64 UEFI kernel. Keep the existing data image. The filter program is linked into the kernel so the guest volume needs no new files.

## Build in WSL

```bash
cd /mnt/c/Projects/snarOS
git switch main && git pull --ff-only origin main && git switch -c phase-91-100
s="/mnt/c/Users/pc/Downloads/snarOS-Phase-91-100-apply.sh"
bash "$s" --check && bash "$s" && make rebuild && make regression
```

Stop on any failed command. The installer checks original files, records a backup path under the WSL home directory and writes a manifest. To reverse an installation, review subsequent changes, restore the replaced files from that backup and remove only new files named in the manifest. The installer leaves staging, commits, push and merge to you.

## Try the guest

After regression, run `make run`. Type each line separately at the snarOS prompt.

```text
version
run emit | run upper
run burst | run count
run err | run count
run /bin/hello.elf | run upper
run burst | run copy | run copy | run count
run emit | run /readme.txt
echo $?
run emit | run count
ps
```

Expect Phase 100, HELLO FROM PIPE, 8192, then a lowercase greeting on stderr followed by 0 on stdout. The disk ELF example prints HELLO FROM RING 3 SNAROS! and the four-stage transfer returns 8192. README.TXT is deliberately invalid as a program. It should produce status 125. The following count should still report 16, and ps should show no leftover children from these pipelines. A successful final filter prints Pipeline exit 0, even if an earlier stage returned a nonzero normal exit code.

## Phase guide

| Phase | Change | Why it matters |
|---|---|---|
| 91 | Per-task standard descriptor slots alongside the four existing file slots | Closing one child's standard handle leaves another child's table intact. |
| 92 | Read, write and close for 0, 1 and 2 | Unconnected stdin gives EOF. Stdout and stderr default to the console. The old write syscall also follows stdout. |
| 93 | One 256-byte circular buffer per adjacent pair | Raw bytes, including zeros, survive wraparound. Queued data stays bounded. |
| 94 | Block on an empty live pipe or insufficient write space | The saved interrupt frame retries int 0x80 after wakeup. The syscall consumes no data before blocking. |
| 95 | Inherit the shell's safe standard handles and bind the pipeline | Spawned tasks have private memory. Ordinary open files and unrelated pipe ends are excluded. |
| 96 | EOF, broken pipe and wakeup on close | Readers drain queued bytes first. A writer whose reader left receives -32. |
| 97 | Parent task ID and syscall 11 | Children can identify the launching shell. A sibling cannot collect a child. |
| 98 | Parent-only wait, endpoint release on exit and resource cleanup | Termination closes endpoints before the parent waits, so a reader can observe EOF immediately. |
| 99 | Two to four scheduled ELF tasks | All stages must load and connect before any runs. A failed launch rolls back earlier tasks. |
| 100 | Hosted tests, binary audit, 128M and 512M QMP cases | Tests exercise cleanup, overflow boundaries, process switching and repeated transfers. |

## Implementation notes

The parser in shell55.c routes a foreground chain of run commands to launch100.c. The launcher resolves disk paths or chooses a mode of user/flow100.c. Each stage gets its own task and address space. The embedded modes are emit, burst, copy, upper, count, err and drop. Burst writes 32 blocks of 256 bytes. Count reads up to 113 bytes per request, so the test exercises partial reads and writer backpressure. Drop closes stdin early. The last stage determines normal status. Failed setup, faults and budget exhaustion report 125.

The standard handle implementation lives in platform/ipc100.inc and task64.c. Syscall 7 reads, 8 writes and 9 closes. RDI selects the descriptor, RSI points at the user buffer and RDX gives the length. The maximum transfer is 256 bytes. Legacy syscall 1 still accepts its pointer in RDI and length in RSI. Blocking relies on the existing single-CPU interrupt-gate critical section and the two-byte int 0x80 instruction.

## Boundaries and evidence

Foreground ELF pipelines use separate scheduled tasks on one CPU. This batch does not implement fork, arbitrary user-initiated child creation, terminal keyboard stdin, user pipe creation, file descriptor duplication, background pipelines, or mixing built-in filters with ELF stages. Existing echo and cat text pipelines use the earlier 4 KiB path. The shell restricts ELF pipelines to interactive use and requires one free task slot per stage.

make audit host-test checks the linked ELF and uses hosted CPU, memory and syscall substitutes. The host tests exercise real queue and scheduler code, repeated failed launches and binary copy correctness. They cannot prove a real Ring 3 return. Run make regression for firmware and guest checks. Inspect build/x86_64/host-91-100.log, serial-128M.log and serial-512M.log if the summary fails. The final expected line is snarOS REGRESSION PASS THROUGH PHASE 100.
