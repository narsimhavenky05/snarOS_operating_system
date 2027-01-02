# snarOS • Phase 121–130 account and file policy

Experimental x86-64 UEFI extension for the Phase 120 tree. This guide numbers individual behaviors and test steps. The ten phases share a host suite and a QMP scenario. Each numbered item below explains a behavior or check, not an independent test result.

## Safe installation

Close QEMU. Run from the WSL repository root on a clean feature branch based on Phase 120. Keep the backup private because the disk includes account data.

```bash
git switch main && git pull --ff-only origin main && git switch -c phase-121-130
script=/mnt/c/Users/pc/Downloads/snarOS-Phase-121-130-apply.sh
bash "$script" --check && bash "$script"
make rebuild && make regression
```

Only after regression succeeds, run `make run`. The installer checks the affected original files, copies originals and any existing `data/snarOS-disk.img` into the printed backup directory under HOME, and installs source files. The guest rewrites a valid 528-byte Phase 120 account file on first login initialization. An interrupted disk update can damage the store. Keep the backup until after a successful reboot. Use separate disposable passwords for test users. There is no universal root password.

## Reproduce a session

On a test disk with a free user slot and unused names, log in as root. Enter passwords only at prompts. Run each command on its own line.

```text
useradd trial
usermod trial tester
groupadd ops
groupjoin ops tester
write /shared/demo.txt ok
chmod 640 /shared/demo.txt
chown tester /shared/demo.txt
chgrp ops /shared/demo.txt
perm /shared/demo.txt
su tester
whoami
pwd
groups
sudo sync
logout
```

Expect tester, /HOME/TRIAL and users ops. The sync prompt asks for the current user's password. Log in again as root and inspect the rule after a reboot. Avoid deleting a real account during testing.

## Source map

The shell forwards account commands to `arch/x86_64/platform/account120.c`. It includes `commands130.inc` for dispatch and `policy130.inc` for validation and authorization. The VFS in `arch/x86_64/storage/vfs64.c` calls the policy before file operations. Metadata lives inside /AUTH.DAT. FAT32 itself does not enforce these permissions. Offline access to the disk and code running with kernel privileges remain trusted.

## 121 • Account retirement

1. Run `userdel tester` only on a disposable account.
2. Require root at the command dispatcher.
3. Find an active login by name.
4. Reject slot zero so the administrator remains available.
5. Mark the chosen slot disabled.
6. Clear the stored password verifier and salt in the current record.
7. Remove supplementary membership bits.
8. Keep home files and the numeric owner reference.
9. Omit the disabled login from `users` and deny a later login.
10. Budget eight total account slots including root. Retirement does not recover a slot or securely erase old disk sectors.

## 122 • Login rename

1. Use `usermod trial tester` as root.
2. Select the old active name.
3. Require a lowercase ASCII letter first.
4. Allow lowercase letters and digits up to eight characters total.
5. Reject an existing login name.
6. Keep the original account slot and UID.
7. Preserve the password record.
8. Preserve the home key independently of the login name.
9. Check that a fresh session starts in /HOME/TRIAL.
10. Check that user creation cannot take over that home key.

## 123 • Group lifecycle

1. Use `groupadd staff` as root.
2. Apply the same name syntax as logins.
3. Reserve root, users and guests.
4. Detect duplicate names before assignment.
5. Allocate one of eight custom slots.
6. Translate its index to a GID from 200 through 207.
7. Use `groupdel staff` to request removal.
8. Reject deletion while a membership remains.
9. Reject deletion while a file rule references that GID.
10. Reuse a group slot only after references are gone.

## 124 • Supplementary membership

1. Run `groupjoin staff tester` as root.
2. Resolve a custom group.
3. Resolve an active non-root account.
4. Set the bit corresponding to the group index.
5. Preserve the primary GID.
6. Use `groups` in the target session to see both kinds of membership.
7. Use supplementary bits for shared-file group checks.
8. Use `groupleave staff tester` to clear a bit.
9. Check the effect after logging back in.
10. Membership alone does not grant guests the users group's shared directory access.

## 125 • Shared-file metadata

1. Create an ordinary file inside /SHARED.
2. Use `perm /shared/demo.txt` to inspect its policy.
3. Resolve relative paths against the current directory.
4. Normalize spelling through the VFS.
5. Limit rules to regular files directly under /SHARED.
6. Treat “Shared default” as broad access for ordinary users.
7. Root can register up to sixteen path rules.
8. A new rule starts with root ownership, users group and mode 660 before the requested change.
9. Block VFS removal of a registered path.
10. Root can use `unprotect /shared/demo.txt` to drop the rule. This immediately restores broad access.

## 126 • Read and write modes

1. Specify exactly three digits with `chmod 640 /shared/demo.txt`.
2. The first digit applies to the owner.
3. The second applies to a matching group.
4. The last applies to other eligible users.
5. Choose 0 for neither permission.
6. Choose 2 for writing or 4 for reading.
7. Choose 6 for both. Execute bits are unsupported.
8. Owner matching takes precedence over group membership.
9. An existing owner needs lookup access to change the mode. Root can recover an unreadable rule.
10. Verify that 777 is rejected and leaves the old rule intact.

## 127 • Owner and group changes

1. Require root for ownership transfers.
2. Run `chown tester /shared/demo.txt`.
3. Resolve an active account.
4. Store the stable slot instead of the mutable login name.
5. Run `chgrp staff /shared/demo.txt`.
6. Resolve the group to a numeric GID.
7. Preserve other fields during each change.
8. Inspect UID, GID and mode with `perm`.
9. Test read-only group access before transferring ownership.
10. Reassign files owned by retired accounts explicitly.

## 128 • Session switch

1. Enter `su tester` from an interactive session.
2. Supply the target account's password.
3. Reject missing accounts and failed authentication.
4. Keep the original session on failure.
5. Record a pending target only after successful verification.
6. Clean up prior jobs and session state.
7. End the old shell and reload the account store.
8. Confirm the target remains enabled.
9. Start a fresh shell with its own home and identity.
10. Logout returns to login. This switch has no nested parent shell.

## 129 • Delegated flush

1. Create a group named `ops`. Its exact name grants this capability.
2. Add only trusted users to it.
3. Accept only the fixed command `sudo sync`.
4. Reject additional arguments.
5. Require root or ops membership.
6. Ask for the caller's own password.
7. Verify each request without caching approval.
8. Invoke the storage flush directly.
9. Print “Storage synced.” on success and retain the caller's identity.
10. This is a single delegated operation. It does not provide a general privileged shell or guarantee physical durability.

## 130 • Upgrade and regression evidence

1. Load the legacy store using the exact supported length and magic.
2. Copy each original login into a stable home field.
3. Validate the expanded store before committing it.
4. Reject disabled root and out-of-range references.
5. Exercise the in-memory writable FAT32 fixture in tests/phase111-120/policy130.inc.
6. Check failed authentication, membership removal, mode rejection and reload.
7. Run the new keyboard sequence from scripts/phase130_cases.py on the fresh 128 MiB guest.
8. Keep earlier persisted-session checks on 256 and 512 MiB guests.
9. Match host markers and ordered serial output before printing individual Phase 121 through 130 results.
10. In the final 1–130 report, legacy 1–17 remain NOT RUN on this architecture. A report fixture checks formatting only.

## Troubleshooting and rollback

“Denied or invalid request.” covers syntax, lookup, permission and capacity failures. Check identity, path, membership and available slots. Review build/x86_64/host-111-120.log and build/x86_64/serial-128M.log. Do not publish disk images or passwords.

To roll back, stop QEMU. Keep a separate copy of the upgraded image if you need recent work. Use the original revision in backup/baseline.txt in a separate Git worktree. Copy the backup's data/snarOS-disk.img into that worktree's data directory before starting Phase 120. If no backup image existed, start with a fresh disk there. An older kernel cannot read the upgraded account format. Never merge disk images into Git.
