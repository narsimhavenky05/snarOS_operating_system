# Phase 51 · Interactive startup and shell

## Installation from Phase 50

Close QEMU and commit the Phase 50 source changes. From the repository root in WSL, run the installer with --check, then run it without that option. It checks the active x86-64 tree, saves replaced files under your home directory and prints the backup path. The companion ZIP contains changed files only. Use one installation method.

Run `make rebuild && make regression && make run`. Keep your persistent image in `data/snarOS-disk.img`. The installer leaves it alone. Regression uses a disposable image.

## Why Hello appeared three times

The Ring 3 tests and the storage boot test share output routines with programs launched interactively. Their messages reached the display before the shell started. Removing the tests would lose evidence that the user process and filesystem paths work.

In arch/x86_64/kernel/kernel64.c, console64_init now runs after the startup checks, immediately before shell64_run. Until then the console has zero columns, so character writes reach the serial port without drawing glyphs. The shell writes the greeting once, sends its readiness marker to serial and draws the prompt. Running `run hello` still writes to the active display. Check serial logs for startup failures.

Expected screen with cursor visible

```text
Welcome to snarOS

Type 'help' for available commands.

snarOS> _
```

The underline occupies the bottom two pixel rows of the next character cell. Every 50 timer ticks while idle the shell toggles the underline. Hiding it restores the backing glyph. No underscore is inserted into the input buffer.

## Try it

1. Type `echo sample` and press Enter. Type `draft`, press Up to recall the command, then Down to restore the draft. Backspace over draft. Use Up and Enter to run the previous command.
2. Run `history`. The last 16 nonempty lines, including history itself, are held in memory. Input is limited to 127 printable characters. History clears on restart. Typed input can also appear in serial logs, so avoid typing secrets.
3. Run `tree /docs` to see CHAIN.TXT and EMPTY.TXT. Try `cd /lab` then `tree` on a disk containing LAB. Paths use the same resolver as ls. The traversal groups children under their directory paths in breadth-first order. A heap queue bounds work to 64 directories, depth 8 and 256 entries. A message flags truncation. It never changes the current directory.
4. Run `run hello` and expect the Ring 3 message and exit code 42. Run `version` to confirm phase 51.
5. Run `reboot` under make run. Wait for a new welcome, then check `cat /lab/lab50/release-notes.txt` if present. Run `shutdown` or `exit` to return to WSL.

## QEMU controls

These commands target the interactive make run launcher only. They do not implement physical ACPI power management. The shell requests a writable disk flush first. Flush failure cancels the request. The launcher pairs a serial marker with the debug-exit status. Shutdown and exit use 33, reboot uses 35. On reboot the launcher checkpoints the same disk and starts another QEMU process under the existing lock. The final serial log covers the last session. The launcher passes through unrecognized errors.

## Test coverage

Use make audit host-test for binary checks and hosted tests. The tests cover framebuffer placement, cursor visibility, serial fallback, history bounds, arrow decoding, directory listing, invalid paths, heap cleanup and simulated launcher decisions. make regression adds QEMU keyboard checks on two RAM configurations and the existing fault variants. Check the actual blinking and power controls manually because the regression guest has no interactive exit device.
