from pathlib import Path
import runpy
h=runpy.run_path(str(Path(__file__).resolve().parents[1]/"phase20/test_runner.py"))
good=h["make_log"]()
markers=("SNAROS P31 RING3 OK","SNAROS P32 ADDRESS ISOLATION OK",
         "SNAROS P33 SYSCALLS OK","SNAROS P34 ELF64 LOAD OK","SNAROS P35 PROCESS REAP OK")
for marker in markers:
    assert marker in good
    h["rejects"](good.replace(marker,""))
h["rejects"](good.replace(markers[1],markers[0]))
print("PASS: boot-log verification rejects missing Ring 3, isolation, syscall, ELF and process lifecycle milestones")
