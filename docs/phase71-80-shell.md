# snarOS • Shell scripting, Phases 71–80

Based on merged Phase 70 (6a98a0b). Use WSL in the repository root. Save the installer outside the checkout.

```bash
git switch main && git pull --ff-only origin main && git switch -c phase-71-80
s="/mnt/c/Users/pc/Downloads/snarOS-Phase-71-80-apply.sh"
bash "$s" --check && bash "$s" && make rebuild && make regression
```

The installer checks the original files, saves replacements and a manifest under your home directory, and writes local files only. Your data disk and project notes stay outside the install. Check the backup path printed during installation. For rollback, first review your edits, then restore replaced files from that backup and remove only the created files named in its manifest.

## Try in snarOS after make run

Enter these in order at the guest prompt. Each row builds on the previous one.

| Phase | Input | Result |
|---|---|---|
| 71 | `set name Nani; get name` | Nani |
| 72 | `env; unset name` | Displays name=Nani then removes it |
| 73 | `set os snarOS; echo "Hello $os"` | Hello snarOS |
| 74 | `calc 7 * 6` | 42 |
| 75 | `let n 1 + 2` | Stores and prints 3 |
| 76 | `test n ge 3` | true |
| 77 | `if n gt 2 echo ready` | ready |
| 78 | `repeat 3 let n n + 1` | 4, 5, 6 on separate lines |
| 79 | `assert $n eq 6; echo passed` | passed |
| 80 | `source /demo80.sh` | Create this file first using the example below |

Use a fresh filename. The first redirect replaces an existing file of that name.

```text
echo 'set count 0' > /demo80.sh
echo 'repeat 3 let count count + 1' >> /demo80.sh
echo 'assert $count eq 3' >> /demo80.sh
echo 'echo total=$count' >> /demo80.sh
source /demo80.sh
```

Expect 1, 2, 3 and total=3. Append a failing line with `echo 'assert 1 eq 2' >> /demo80.sh`. Run source again and look for `Script error at line 5`. Remove the demo with `rm /demo80.sh` when finished.

## Language and implementation

- Session variables live in the foreground shell. There are 16 slots, names up to 15 ASCII letters, digits or underscores with a non-digit first character, and nonempty values up to 95 bytes. Reboot clears them. They are not exported to Ring 3.
- shell55.c scans quotes and operators before executing the command. Use $name or ${name} in arguments. Single quotes or an escaped dollar preserve literal text. An expansion cannot introduce new semicolon or redirection operators. Spaces still separate operands in the small command grammar.
- lang80.inc is included in shell55.c. Arithmetic takes two signed 32-bit decimal operands or numeric variable names. Separate every token with spaces. Operators are + - * / %. Division truncates toward zero. Invalid operands, zero divisors or overflow stop the chain and preserve the destination.
- eq and ne compare literal strings. Use $n for its value. lt, le, gt and ge use numeric operands. test prints a boolean. assert stops on false. if takes one condition and one command. repeat accepts 0–32 iterations. Use bare numeric variable names inside let for an updated value each iteration. Dollar expansion happens once before the loop.
- Body commands use the script allowlist. Nested loops, nested conditions, nested source and shutdown inside scripts are rejected. There is no else clause. Scripts retain the existing supported redirections. Review scripts before running them.
- Scripts allow 4096 bytes, 64 lines, 127 characters per line and eight commands per line. Syntax is checked before execution. Failed assertions, parser errors, arithmetic failures and failed redirections stop execution. Earlier changes remain. Legacy commands that only print an error cannot report failure to source.
- Run make audit host-test for build and hosted checks. make regression also exercises real QMP keyboard input on the 128M and 512M boots. A deliberate failed assertion in /fail80.sh on the isolated test disk verifies diagnostics. The final report requires both serial logs and hosted evidence. If it stops, inspect build/x86_64/host-41-45.log and serial-128M.log or serial-512M.log in the same directory.
