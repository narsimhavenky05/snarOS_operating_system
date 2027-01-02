"""Run only after the current host, QEMU and expected-fault tests succeed."""
from pathlib import Path
import sys
sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from phase63_70 import CHECKS, proof
from phase110_cases import verify110
from phase130_cases import report_policy

ACCOUNT_NAMES = ['identity and UID', 'primary groups', 'FAT32 account persistence', 'password verification', 'login and logout', 'home directories', 'file access policy', 'process credentials', 'privilege enforcement', 'session isolation']
def report_accounts(build):
    host = (build/"host-111-120.log").read_text(errors="replace").splitlines()
    errors = {phase: [] for phase in range(111,121)}
    for phase in errors:
        if host.count(f"CHECK {ACCOUNT_NAMES[phase-111]} OK") != 1:
            errors[phase].append("missing or duplicate host check")
    if "PASS PBKDF2 interoperability" not in host:
        errors[114].append("missing PBKDF2 comparison")
    if "Account host checks complete" not in host:
        errors[120].append("host suite incomplete")
    for ram in ("128M","256M","512M"):
        log=(build/f"serial-{ram}.log").read_text(errors="replace")
        # Verify actual console order, then present results by phase number.
        proof=[(115,"Signed in as root"), (111,"\nroot\n"), (111,"uid=0 gid=0")]
        if ram=="128M":
            proof.append((113,"User created."))
        proof.extend([(115,"login: "), (113,"Signed in as alice"),
                      (112,"uid=1000 gid=100"), (112,"\nusers\n"),
                      (116,"/HOME/ALICE"), (116,"HOME=/HOME/ALICE"),
                      (118,"USER=alice"), (119,"Permission denied."),
                      (117,"Cannot open file."), (120,"login: ")])
        pos=0
        for phase, marker in proof:
            at=log.find(marker,pos)
            if at<0:
                errors[phase].append(f"{ram} missing {marker!r}")
            else:
                pos=at+len(marker)
        if "testroot128x" in log or "testuser128x" in log:
            errors[114].append(f"{ram} echoed a test password")
        if "Signed in as alice" not in log:
            errors[115].append(f"{ram} second login missing")
    for phase,name in enumerate(ACCOUNT_NAMES,111):
        if errors[phase]:
            print(f"PHASE {phase} {name} FAIL ("+", ".join(errors[phase])+")")
        else:
            print(f"PHASE {phase} {name} PASS (host + QEMU 128M/256M/512M)")
    if any(errors.values()):
        raise SystemExit("Account regression incomplete")

def report_early(build):
    import contextlib, io, runpy
    runner=runpy.run_path(str(Path(__file__).with_name("phase18-qemu.py")))
    print("=== snarOS phase report 1-130 | target x86-64 UEFI ===")
    for n in range(1,18):
        print(f"PHASE {n} legacy i686 milestone NOT RUN (x86-64 target)")
    ram=("128M","256M","512M")
    logs=[(build/f"serial-{r}.log").read_text(errors="replace") for r in ram]
    stats=[runner["check_normal"](log) for log in logs]
    runner["check_growth"](stats[0],stats[-1])
    for v in range(1,5):
        path=build/f"phase{19 if v<4 else 21}-fault-{v}"/"serial-128M.log"
        with contextlib.redirect_stdout(io.StringIO()):
            runner["check_fault"](path.read_text(errors="replace"),v)
    names=("UEFI and ELF64 boot","CPU exception handling","physical memory","virtual memory",
           "kernel heap","local APIC","ACPI and IOAPIC","hardware timer","task context",
           "preemptive scheduling","synchronization","keyboard IRQ","kernel shell",
           "Ring 3 entry","address isolation","system calls","ELF64 loading","process reaping",
           "PCI discovery","block device","VirtIO read","VFS directories","FAT32 and disk ELF",
           "disk partition","writable block device","FAT32 mutation")
    for n,name in enumerate(names,18):
        if not all(f"SNAROS P{n} " in log for log in logs):
            raise SystemExit(f"PHASE {n} missing boot evidence")
        print(f"PHASE {n} {name} PASS (QEMU 128M/256M/512M)")
    storage=(build/"host-41-45.log").read_text()
    disk=(build/"host-46-50.log").read_text()
    power=(build/"host-51.log").read_text()
    first=logs[0]
    def check(n,name,scope,*checks):
        if not all(checks):
            raise SystemExit(f"PHASE {n} {name} FAIL (missing evidence)")
        print(f"PHASE {n} {name} PASS ({scope})")
    check(44,"file descriptors","host + QEMU 128M","PASS: descriptor ownership" in storage,"Filesystem syscalls OK" in first,"Process exit: 43" in first)
    check(45,"data persistence","QEMU 256M/512M",all("fd persistence proof" in l and "alphabeta" in l for l in logs[1:]))
    check(46,"disk validation and recovery","host","PHASE 46-50 HOST STORAGE PASS" in disk,"FSCK OK" in disk)
    check(47,"sector cache","host","PASS: sector cache hit, update and delete invalidation" in storage)
    check(48,"long file names","host + QEMU","24 long names" in storage,all("release-notes.txt" in l for l in logs[1:]))
    check(49,"file copy","host + QEMU 128M","actual shell copy/move" in storage,"Copied." in first)
    check(50,"file move","host + QEMU 128M","no overwrite" in storage,"Moved." in first)
    check(51,"history and power","host + QEMU","PASS: Phase 51 history" in power,"PASS: simulated QEMU restart" in power,all("SNAROS P30 CMD history" in l for l in logs))
    def editing(n,name,needle):
        check(n,name,"host + QEMU 128M","PASS: Phase 52-55 editing" in storage,needle in first)
    editing(52,"line editing","SNAROS P30 CMD echo\nok\n")
    editing(53,"completion","SNAROS P30 CMD cat\nsnarOS storage online.")
    editing(54,"command chaining","\na\nSNAROS P30 CMD pwd")
    editing(55,"redirection and scripts","SNAROS P30 CMD source\nSNAROS P30 CMD echo\ndone\n")


def summary(build):
    report_early(build)
    host = {group: (build / f"host-{group}.log").read_text(errors="replace").splitlines()
            for group in ("36-40", "41-45", "91-100")}
    boots = {ram: (build / f"serial-{ram}.log").read_text(errors="replace").splitlines()
             for ram in ("128M", "512M")}
    tests = [
        (56, "Redirection", "PASS: Phase 56 redirection bounds"),
        (57, "Quoting", "PASS: Phase 57 shell quoting"),
        (58, "Ctrl shortcuts", "PASS: Phase 58 Ctrl shortcuts"),
        (59, "File counts", "PASS: Phase 59 file line, word and byte counts"),
        (60, "CRC32", "PASS: Phase 60 IEEE CRC32 known vector, empty file, changed data and invalid paths"),
        (61, "Range reads", "PASS: Phase 61 exact FAT32/VFS byte ranges, fragmented boundaries, EOF, invalid ranges, read failures and corruption"),
        (62, "Buffered streams", "PHASE 62 BUFFERED STREAM HOST PASS"),
    ]
    tests.extend((num, title, f"PASS: Phase {num} {title}") for num, (title, _) in CHECKS.items())
    markers = {61: "SNAROS P61 FAT32 RANGE READ OK", 62: "SNAROS P62 BUFFERED STREAM OK"}
    missing = []
    if "PASS: Phase 90 scheduler transitions and output bounds" not in host["41-45"]:
        missing.append("scheduler transitions")
    for phase, label, evidence in tests:
        group = "91-100" if phase >= 91 else "36-40" if phase in markers else "41-45"
        if evidence not in host[group]:
            missing.append(f"Phase {phase} host test in host-{group}.log")
        if phase in markers:
            for ram, lines in boots.items():
                if markers[phase] not in lines:
                    missing.append(f"Phase {phase} boot check in serial-{ram}.log")
    for ram, lines in boots.items():
        serial = "\n".join(lines)
        cursor = 0
        for num, (_, checks) in CHECKS.items():
            for command, output in checks:
                expected = proof(command, output)
                position = serial.find(expected, cursor)
                if position >= 0:
                    cursor = position + len(expected)
                else:
                    missing.append(f"Phase {num} {command} in serial-{ram}.log")
    if missing:
        raise SystemExit("FAIL: missing test evidence\n" + "\n".join(missing))
    for phase, label, _ in tests:
        scope = "host + QEMU 128M/512M" if phase >= 61 else "host"
        print(f"PHASE {phase} {label} PASS ({scope})")
    if "PHASE 101-110 HOST PASS" not in (build/"host-101-110.log").read_text().splitlines():
        raise SystemExit("Missing userspace host evidence")
    for ram in ("128M","256M","512M"):
        verify110((build/f"serial-{ram}.log").read_text(errors="replace"))
    for i,name in enumerate(("stdin","TTY","argv","envp","runtime","syscalls","utilities","PATH","Ring 3 shell","recovery"),101):
        print(f"PHASE {i} {name} PASS (QEMU 128M/256M/512M)")
    report_accounts(build)
    report_policy(build)
    print("snarOS REGRESSION PASS THROUGH PHASE 130 (x86-64 phases 18-130, legacy 1-17 not run)")

if __name__ == "__main__":
    summary(Path(sys.argv[1]))
