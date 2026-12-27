#!/usr/bin/env python3
"""Verify PMM positive boot acceptance cannot ignore missing or leaked stats."""
import runpy
from pathlib import Path
checker=runpy.run_path(str(Path(__file__).resolve().parents[2]/"scripts/phase18-qemu.py"))
markers=checker["MARKERS"]
def make_log(conventional=20000,cap=64*1024**3,managed=19000,free=19000,allocated=0):
    values={"SNAROS P20 PMM LIMIT BYTES ":cap,
            "SNAROS P20 PMM MANAGED FRAMES ":managed,
            "SNAROS P20 PMM FREE FRAMES ":free,
            "SNAROS P20 PMM ALLOCATED FRAMES ":allocated,
            "SNAROS P21 ROOT ":0x1000000,"SNAROS P21 TABLE PAGES ":16,
            "SNAROS P22 HEAP BYTES ":131072,"SNAROS P22 HEAP FRAMES ":32,
            "SNAROS P23 APIC MODE ":1,"SNAROS P23 APIC ID ":0,
            "SNAROS P23 APIC VERSION ":0x50014,"SNAROS P23 SELF IPI COUNT ":2,
            "SNAROS P25 TICKS ":12,"SNAROS P27 SWITCHES ":5,"SNAROS P28 BLOCKS ":2}
    lines=[]
    for marker in markers:
        lines.append(marker+(f"0x{values[marker]:016x}" if marker in values else ""))
        if marker=="SNAROS P18 MEMORY MAP OK":lines.append(f"SNAROS P18 CONVENTIONAL PAGES 0x{conventional:016x}")
    return "\n".join(lines)+"\n"
def rejects(log):
    try:checker["check_normal"](log)
    except RuntimeError:return
    raise AssertionError("Invalid PMM log accepted")
good=make_log()
assert checker["check_normal"](good)==(20000,19000)
checker["check_growth"]((20000,19000),(100000,99000))
for a,b in [((10,9),(10,10)),((10,9),(20,9))]:
    try:checker["check_growth"](a,b)
    except RuntimeError:pass
    else:raise AssertionError("Invalid growth accepted")
for bad in (make_log(free=18999,allocated=1),make_log(managed=20001,free=20001),
    make_log(cap=8192),make_log(cap=128*1024**3),make_log(managed=0,free=0),
    good.replace("SNAROS P20 PMM STRESS OK",""),good+"SNAROS P19 PANIC\n",
    good+"SNAROS P20 PMM FREE FRAMES 0x0000000000004a38\n",
    good.replace("PHASE 20 PHYSICAL MEMORY PASS","")):rejects(bad)
print("PASS: QEMU parser rejects missing PMM markers, invalid counters, leaks and non-growing RAM")
