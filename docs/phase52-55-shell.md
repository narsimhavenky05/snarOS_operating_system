# snarOS Phase 52–55 · Shell guide

## Applying the update

Close QEMU. From the Phase 51 repository root run the installer with `--check`, then without it. The installer checks the old files before replacement and backs up the originals under your home directory. The ZIP contains just the changed files for review. The installer leaves data/snarOS-disk.img alone.

Run `make rebuild && make regression && make run`. Look for PHASE 52-55 SHELL REGRESSION PASS. The regression guest uses a disposable disk. The following examples in make run use your persistent disk. Use fresh filenames since > replaces existing files.

## 52 · Editing a command

Type eco, press Left, type h, press End and type a space followed by test. Enter should print test. Home and End move within the current input. Delete removes the character under the cursor. Backspace removes the previous one. Up and Down still recall history and restore your draft.

key64.c decodes extended make codes. edit55.c maintains the input length and cursor position independently. After inserting a character the editor redraws the suffix and moves back by its length. console64_move converts the two-dimensional cursor to a cell index so a movement can cross a wrapped row. The editor supports 127 printable ASCII characters. It assumes enough visible rows for the prompt plus the input. The serial log records redraws and is not a cursor-aware terminal.

## 53 · Tab

Try his then Tab, or cat /rea then Tab. Press Enter separately. Completion at the end of a line uses the common prefix for multiple matches. No match leaves the text intact. Directories gain a trailing slash. Completion reads names from the mounted FAT32 volume via the current directory. Names can appear uppercase. Tab does not enumerate alternatives or parse quoted arguments.

## 54 · Chaining and redirection

```text
echo one; echo two
echo first > demo55.txt
echo second >> demo55.txt
cat demo55.txt
pwd > where55.txt
```

A semicolon runs commands in order. The parser validates syntax before executing up to eight commands per line. Ordinary command errors do not automatically stop subsequent commands. Operations are not rolled back. Only echo, pwd and cat support redirection. A single > replaces the target. A double >> appends, creating the file if needed. Output is text with normal command newline behavior. cat uses the existing 4096-byte input limit. The output file limit is 64 KiB. Use cp for binary files.

Use single quotes around literal operators, for example `echo 'one; two'`. Pipes, conditional chains, input redirection and shell expansion are unsupported.

## 55 · Running a script

```text
echo 'echo Hello from snarOS' > demo55.sh
echo 'pwd; version' >> demo55.sh
cat demo55.sh
source demo55.sh
```

source reads a snapshot, checks the whole script, then runs it. The interpreter accepts up to 4096 bytes, 64 lines and 127 characters per line. It handles LF and CRLF, converts tabs to spaces and skips empty lines and whole-line # comments. Allowed commands are echo, pwd, cat, ls, stat, tree, time, version, help, mem and ps. Nested source, program launch, shutdown, reboot and direct file management are disabled. Redirection can still overwrite files. Review scripts before running them. There are no loops, variables or POSIX shell compatibility.

## Tests

Hosted checks exercise actual FAT32 files, directory completion, insertion and deletion, command limits, malformed redirection, append, script execution and rejection of power commands and recursion. The QEMU runner adds live keyboard tests for editing, Tab, chaining and a short script. If a live check fails, inspect the serial and QEMU logs under build/x86_64. Keep your existing persistent disk.
