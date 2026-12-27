from pathlib import Path
import runpy
h=runpy.run_path(str(Path(__file__).resolve().parents[1]/"phase20/test_runner.py"))
good=h["make_log"]()
for marker in ("SNAROS P24 ACPI MADT IOAPIC OK","SNAROS P24 ISA IRQ1 ROUTE OK",
               "SNAROS P25 HPET CALIBRATION OK","SNAROS P25 TIMER IRQ OK",
               "SNAROS P26 GUARDED TASKS OK","SNAROS P27 PREEMPTION OK",
               "SNAROS P28 SYNC OK","SNAROS P29 PS2 IRQ QUEUE READY","SNAROS P30 SHELL READY"):
    assert marker in good;h["rejects"](good.replace(marker,""))
print("PASS: boot-log verification requires each phase 24-30 milestone")

for marker in ("SNAROS P25 TICKS ","SNAROS P27 SWITCHES ","SNAROS P28 BLOCKS "):
    import re
    h["rejects"](re.sub(re.escape(marker)+r"0x[0-9a-f]+",marker+"0x0000000000000000",good))
