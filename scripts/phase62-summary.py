"""Run only after the current host, QEMU and expected-fault tests succeed."""
from pathlib import Path
import sys
sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from phase63_70 import CHECKS, proof
from phase110_cases import verify110

def summary(build):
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
    print("snarOS REGRESSION PASS THROUGH PHASE 110")

if __name__ == "__main__":
    summary(Path(sys.argv[1]))
