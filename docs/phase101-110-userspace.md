# snarOS • Phases 101–110
## Interactive Ring 3 programs on x86-64 UEFI

Starting point is Phase 100, main dbae3d4. This release adds a foreground user shell with a kernel supervisor. The existing shell remains available for recovery, builtins, scripts, disk jobs and legacy pipelines. The new shell has no authority separation from the owner of the console. It can request legacy commands including power operations.

## Build and verification

From a clean Phase 100 checkout in WSL, run the downloaded installer with --check and then without it. The preflight checks source hashes and new file destinations. The installer backs up replaced files under HOME and writes a manifest. It changes no branches, commits or disk images. Use a separate branch. Back up valuable persistent data before any OS test.

    make rebuild && make regression
    make run

The final expected line is “snarOS REGRESSION PASS THROUGH PHASE 110”. The host suite alone cannot establish that user mode boots. The QMP test drives PS/2 input in 128, 256 and 512 MiB VMs with a temporary data disk. The summary reads host-101-110.log and serial-128M.log, serial-256M.log and serial-512M.log under build/x86_64. For a failure, start with the first failed command and the matching serial log. A missing marker is a failure.

## Implementation map

### 101 • Keyboard to stdin

101.1 PS/2 IRQ bytes enter the existing queue. 101.2 The foreground program calls read on fd 0. 101.3 The kernel recognizes the shell or the first foreground stage. 101.4 Pipe input retains priority for downstream stages. 101.5 A private channel marks the saved frame blocked. 101.6 The scheduler runs another task. 101.7 The supervisor polls once per tick. 101.8 It copies to writable user pages. 101.9 An offset retains short-read tails. 101.10 The saved RAX receives a byte count or error before the task becomes ready.

### 102 • Terminal modes

102.1 Canonical input buffers a line. 102.2 The editor supports insertion and deletion. 102.3 History navigation belongs to the shell. 102.4 Enter adds LF. 102.5 Ctrl+D on an empty line returns zero. 102.6 Ctrl+D after text submits it without LF. 102.7 Ctrl+C cancels a canonical read, with status 130 for an interrupted foreground group. 102.8 Raw mode returns one decoded key. 102.9 Hidden input suppresses text echo and accepts backspace and Ctrl+U. 102.10 Collection resets mode and pending bytes. Hidden input is an echo option, not a password service. Ctrl+C does not interrupt arbitrary compute loops.

### 103 • Startup arguments

103.1 Tokenize in place. 103.2 Preserve quoted spaces. 103.3 Preserve empty arguments. 103.4 Use null tokens as pipeline separators. 103.5 Pack each stage into 192 bytes including terminators. 103.6 Cap argc at 16 including the executable. 103.7 Copy the request in chunks of at most 256 bytes. 103.8 Check every terminator before starting the task. 103.9 Place a terminated pointer vector in the top stack page. 103.10 Set RDI to argc, RSI to argv and RDX to envp. This is a snarOS startup ABI.

### 104 • Environment

104.1 Initialize OS. 104.2 Provide ARCH. 104.3 Set HOME to root. 104.4 Configure PATH. 104.5 Identify SHELL. 104.6 Refresh PWD after legacy commands. 104.7 Resolve an existing set variable by name. 104.8 Explicit export copies a snapshot. 104.9 Each process gets independent strings. 104.10 Limit the table to 16 entries including defaults, 127 bytes each. Re-export changed values. Restarting the user shell resets exports.

### 105 • Minimal C runtime

105.1 An aligned stack enters _start. 105.2 A call establishes C stack alignment. 105.3 envinit copies the environment. 105.4 Invoke main. 105.5 Forward its return value to exit. 105.6 Implement memory copy and move. 105.7 Compare strings and bytes. 105.8 Check decimal overflow. 105.9 Format unsigned numbers. 105.10 Split long prints into bounded writes. This is a freestanding subset with no dynamic linker or standard C library dependency.

### 106 • Syscall interface

106.1 int 0x80 carries a number in RAX. 106.2 RDI, RSI and RDX carry parameters. 106.3 Translate negative returns to errno. 106.4 Open absolute and PWD-relative files. 106.5 Read. 106.6 Write. 106.7 Seek to an absolute position. 106.8 Close. 106.9 Query PID and parent. 106.10 Use session requests 12–18 for legacy dispatch, spawn, wait, terminal mode, export, cwd and status. Task zero owns and reaps children, so ids reports ppid=0.

### 107 • ELF utilities

107.1 hello prints a greeting. 107.2 echo joins arguments. 107.3 cat reproduces input. 107.4 wc counts LF, words and bytes. 107.5 head selects initial lines. 107.6 tail selects final lines. 107.7 grep uses literal case-sensitive substrings. 107.8 env and args inspect the startup ABI. 107.9 input and ids exercise terminal and process calls. 107.10 fault deliberately executes UD2 inside a disposable process. Text filters buffer up to 64 KiB. Console rendering sanitizes nonprintable bytes.

### 108 • Command discovery

108.1 apps lists the catalog. 108.2 which prints the resolved name. 108.3 Recognize bare names. 108.4 Accept the .elf suffix. 108.5 Recognize /usr/bin paths. 108.6 Accept /bin aliases under exec. 108.7 PATH must contain a supported catalog directory for bare names. 108.8 Validate again in the kernel. 108.9 Return 127 for missing exec targets. 108.10 Keep the original run /bin/hello.elf disk path. The catalog is embedded in the kernel and is not mounted on FAT32. ls /usr/bin and arbitrary PATH directory traversal are outside this release.

### 109 • Ring 3 shell

109.1 Reserve the high slot when available. 109.2 Print the normal prompt. 109.3 Read up to 128 bytes. 109.4 Parse user commands. 109.5 Delegate legacy commands using the kernel's saved input. 109.6 Create one to four foreground stages. 109.7 Wire Phase 100 pipes before enabling execution. 109.8 Wait for the whole group. 109.9 Publish status for the old shell. 109.10 Use kernel or empty Ctrl+D to enter recovery and ushell to return. Old syntax such as run emit | run count remains separate from exec echo abc | wc. Use legacy syntax for redirection, jobs and scripting.

### 110 • Failure handling and tests

110.1 Reject invalid launch sizes. 110.2 Roll back partially created groups. 110.3 Release pipe endpoints. 110.4 Reap file handles, spaces and stacks. 110.5 Report abnormal child termination as 125. 110.6 Exercise shellfault and restart. 110.7 Test short reads and stack layout with host mocks. 110.8 Validate every linked application with user64_elf_plan. 110.9 Test the console at three RAM sizes. 110.10 Require ordered serial proof and the host pass marker before reporting success. Further work includes long-running stress tests and hardware validation.

## QEMU walkthrough

| Command | What to look for |
|---|---|
| version | phase 110 |
| whoami110 | Ring 3 shell |
| args "hello world" 42 | argc = 3 and argv[1] = hello world |
| set nick nani, then export nick, then exec env nick | nani |
| input | Type nani and press Enter for Hello nani! |
| input raw | Press z without Enter |
| input hidden | Type sample text then Enter. Only the acknowledgement appears |
| exec cat /readme.txt | snarOS storage online. |
| exec echo abc &#124; wc | 1 1 4 |
| exec fault, then status | 125 |
| shellfault, then ushell | Recovery prompt followed by a fresh user shell |

## Reading the code

Start with user/u110/shell.c and follow launch into arch/x86_64/platform/bridge110.inc. Inspect abi110.h for the bounded request layout. lib.c contains the syscall entry and C runtime. apps.c is compiled multiple times with one APP110 selector per ELF. kernel/apps110.S embeds those files using the build rules in arch/x86_64/target.mk. The QMP sequence is in scripts/phase110_cases.py. The host checks under tests/phase101-110 use substitute devices and memory for selected tests.
