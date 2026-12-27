from pathlib import Path
import runpy
h=runpy.run_path(str(Path(__file__).resolve().parents[1]/"phase20/test_runner.py"))
good=h["make_log"]()
for line in ("SNAROS P22 BACKING ROLLBACK OK","SNAROS P22 GROW AND REALLOC OK","SNAROS P22 STRESS AND OWNERSHIP OK",
             "SNAROS P23 LEGACY PIC MASKED","SNAROS P23 LOCAL APIC CONFIG OK",
             "SNAROS P23 SPURIOUS NO EOI OK","SNAROS P23 REAL IRQ EOI OK"):
    h["rejects"](good.replace(line,""))
for original,replacement in (
    ("HEAP FRAMES 0x0000000000000020","HEAP FRAMES 0x0000000000000021"),
    ("SELF IPI COUNT 0x0000000000000002","SELF IPI COUNT 0x0000000000000001"),
    ("APIC MODE 0x0000000000000001","APIC MODE 0x0000000000000000")):
    assert original in good;h["rejects"](good.replace(original,replacement))
print("PASS: log parser rejects missing heap/IRQ proof and incorrect ownership or IPI counts")
