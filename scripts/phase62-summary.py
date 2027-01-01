"""Run only after the current host, QEMU and expected-fault tests succeed."""
from pathlib import Path
import sys

def summary(build):
    host = {group: (build / f"host-{group}.log").read_text(errors="replace").splitlines()
            for group in ("36-40", "41-45")}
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
    markers = {61: "SNAROS P61 FAT32 RANGE READ OK", 62: "SNAROS P62 BUFFERED STREAM OK"}
    missing = []
    for phase, label, proof in tests:
        group = "36-40" if phase >= 61 else "41-45"
        if proof not in host[group]:
            missing.append(f"Phase {phase} host test in host-{group}.log")
        if phase in markers:
            for ram, lines in boots.items():
                if markers[phase] not in lines:
                    missing.append(f"Phase {phase} boot check in serial-{ram}.log")
    if missing:
        raise SystemExit("FAIL: missing test evidence\n" + "\n".join(missing))
    for phase, label, _ in tests:
        scope = "host + QEMU 128M/512M" if phase in markers else "host"
        print(f"PHASE {phase} {label} PASS ({scope})")
    print("snarOS REGRESSION PASS THROUGH PHASE 62")

if __name__ == "__main__":
    summary(Path(sys.argv[1]))
