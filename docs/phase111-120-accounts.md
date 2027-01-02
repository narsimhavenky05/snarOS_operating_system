# snarOS · Phases 111–120
## Local console accounts and access control

Baseline c501318, x86-64 UEFI. This is a learning implementation for a single console on a trusted QEMU host. Use throwaway passwords and a disposable disk. A host with write access to the image can replace the account database or the boot image. There is no disk encryption, authenticated boot, or tamper-resistant account storage.

### Install and test

Close QEMU first. On a clean branch based on Phase 110, run the installer with --check and then without it. It checks the contents of every file being replaced. It backs up the affected sources and any existing data/snarOS-disk.img into a private directory under HOME. Keep that directory. No remote push is performed.

    make rebuild && make regression
    make run

The regression suite uses a temporary copy of the data image. Its synthetic account credentials do not configure the interactive disk. Allow time for password derivation in software emulation. The new CI timeout is 35 minutes. A successful full run ends with “snarOS REGRESSION PASS THROUGH PHASE 120”.

### First interactive boot

The first person at the console of a writable disk without AUTH.DAT enrolls root. Choose a unique 12–63 character printable ASCII test password and type it twice. Characters stay hidden. There is no default password. At subsequent boots enter root at login and supply that disk's password. A missing database triggers fresh enrollment. Keep the host disk private. An invalid or unreadable database can lock the console until an offline restore.

    whoami
    id
    shellinfo
    useradd nani
    users
    logout

Type a separate password twice when prompted by useradd. Log in as nani. On a new disk the first additional account has UID 1000 and GID 100. Try each command separately.

    whoami
    id
    groups
    pwd
    exec env
    write note.txt hello
    cat note.txt
    exec cat /auth.dat
    useradd other
    passwd
    logout

Expect /HOME/NANI, a successful note read, a rejected database read, and denied account creation. passwd needs the current password followed by the new one twice. Log in again and verify the file. As root, guest nani removes access to /SHARED and member nani restores it. Verify changes on the next login. Use root for shutdown or reboot.

### Subphase map

Each numbered item identifies an implementation step or a specific verification point, not an independent certification.

#### 111 · Identity
1. Keep a signed session index. 2. Represent a locked console with -1. 3. Reserve index zero for root. 4. Assign regular UIDs starting at 1000. 5. Derive identity from the selected record. 6. Return the name with whoami. 7. Print numeric credentials with id. 8. Preserve the shell diagnostic as shellinfo. 9. Update help. 10. Update the QMP diagnostic and version expectations.

#### 112 · Primary groups
1. Give root GID 0. 2. Set users to 100. 3. Set guests to 101. 4. Give new users GID 100. 5. Show the primary group with groups. 6. Limit reassignment to root. 7. Validate the target name. 8. Prevent reassignment of root. 9. Write the new record. 10. Check the effect on shared directory access. Supplementary groups are outside this milestone.

#### 113 · Account database
1. Reserve /AUTH.DAT. 2. Store the format tag. 3. Store the iteration count. 4. Store a revision. 5. Allow eight accounts including root. 6. Require 1–8 lowercase alphanumeric characters starting with a letter. 7. Reject duplicate names. 8. Validate the root record and GIDs. 9. Use exclusive first creation and FAT replace for updates. 10. Flush after writes. The binary layout is specific to this x86-64 build. There is no migration utility.

#### 114 · Password verification
1. Read directly from the keyboard queue. 2. Suppress echo and history. 3. Reject overflow. 4. Confirm new passwords. 5. Mix a random per-build seed with the timestamp counter, account slot and revision for a 16-byte salt. 6. Store the salt. 7. Derive 32 bytes with PBKDF2-HMAC-SHA256 at 600,000 iterations. 8. Compare all digest bytes. 9. Clear temporary buffers. 10. Compare outputs against Python hashlib. This custom freestanding implementation has no independent security review. Salt diversification is not a general-purpose kernel random generator. Rebuilding the account object can change the binary.

#### 115 · Session lifecycle
1. Require a writable mounted volume. 2. Distinguish first enrollment from returning login. 3. Prompt for a name. 4. Perform a password derivation even for unknown names. 5. Delay after failed attempts. 6. Enter the home directory. 7. Launch the user shell. 8. Interpret login and logout as session termination. 9. Clear history, variables and jobs. 10. Send a regular user back to login on shell exit or fault. Root retains the kernel recovery shell.

#### 116 · Homes
1. Reserve /HOME. 2. Construct a canonical short directory name. 3. Reject pre-existing homes at enrollment. 4. Create /SHARED. 5. Create the private directory. 6. Keep root at /. 7. Set HOME. 8. Set USER. 9. Refresh PWD. 10. Verify the home after relogin. Directory creation and account updates are separate disk operations. An interrupted enrollment can leave an orphan home.

#### 117 · File access
1. Normalize absolute names. 2. Match full directory boundaries. 3. Block ordinary access to AUTH.DAT. 4. Allow writes below the owner's home. 5. Protect the home directory itself. 6. Allow users-group shared writes below /SHARED. 7. Deny guests shared access. 8. Permit common documentation and binary reads. 9. Reject unrelated paths for regular users. 10. Check descriptor opens as well as VFS mutations. FAT32 ownership is inferred from paths. There are no per-file mode bits, chmod or chown.

#### 118 · Task credentials
1. Store UID and GID in task state. 2. Snapshot the active login at user process creation. 3. Inherit an existing task's credentials for children. 4. Use the console identity for the kernel broker. 5. Identify the running task at the VFS boundary. 6. Reject stale UID. 7. Reject stale GID. 8. Prevent export from replacing USER or HOME. 9. Reap background tasks on logout. 10. Test a mismatched task owner.

#### 119 · Privilege enforcement
1. Handle identity commands in the broker. 2. Reserve useradd for root. 3. Reserve guest and member for root. 4. Require password verification before passwd. 5. Limit ordinary users to a small command list and embedded applications. 6. Keep legacy scripts and jobs privileged. 7. Deny power commands to regular users. 8. Guard recovery entry. 9. Clear the visible console on logout. 10. Test denied operations. Account commands must be standalone. This is an initial console policy, not full OS isolation.

#### 120 · Verification
1. Build with warnings as errors. 2. Audit ELF and EFI binaries. 3. Run existing hosted suites. 4. Compare password results with hashlib. 5. Use the actual FAT driver against a RAM copy of the test disk. 6. Verify incorrect and replaced passwords. 7. Check directory boundary and group cases. 8. Drive enrollment at 128 MiB in QEMU. 9. Test returning logins at 256 and 512 MiB. 10. Require ordered serial evidence and the host marker before reporting a full pass.

### Source reading order

Start with arch/x86_64/platform/shell64.c and account120.c. Follow the blocked shell request in bridge110.inc and ownership in task64.c. Read storage/vfs64.c and platform/fd64.c together for access decisions. The verifier is in platform/kdf120.c. Host fixtures live in tests/phase111-120. The QMP flow is in scripts/phase18-qemu.py.

### Recovery

Stop QEMU. Preserve the current disk separately before restoring an older copy. The installer backup contains baseline.txt, created.txt, replaced files and the pre-install disk when one existed. Restoring an old disk loses newer changes and can restore older credentials. Never commit the data directory or the backup.
