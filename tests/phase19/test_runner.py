#!/usr/bin/env python3
"""Verify that the log checker rejects wrong, incomplete or false success logs."""
import contextlib, io, runpy
from pathlib import Path
checker=runpy.run_path(str(Path(__file__).resolve().parents[2]/"scripts/phase18-qemu.py"))
preamble="\n".join(checker["PREAMBLE"])+"\n"
def log(variant,vector,error):
    return preamble+f"SNAROS P19 FATAL TEST=0x{variant:016x}\nSNAROS P19 PANIC\nVECTOR=0x{vector:016x}\nERROR=0x{error:016x}\n"+ "".join(f"{name}=0x0000000000001000\n" for name in ("RIP","RSP","CS","SS","RFLAGS","FRAME","RAX","R15"))+"SNAROS P19 HALTED\n"
def expect_failure(value,variant):
    try:checker["check_fault"](value,variant)
    except RuntimeError:return
    raise AssertionError("Incorrect fault log accepted")
with contextlib.redirect_stdout(io.StringIO()):
    for variant,(vector,error) in checker["FAULTS"].items():
        good=log(variant,vector,error)
        checker["check_fault"](good,variant)
        expect_failure(log(variant,vector+1,error),variant)
        expect_failure(log(variant,vector,error+1),variant)
        expect_failure(good.replace("SNAROS P19 HALTED",""),variant)
        expect_failure(good+"PHASE 19 CPU FOUNDATION PASS\n",variant)
        expect_failure(good.replace("RIP=0x0000000000001000","RIP=0x0000000000000000"),variant)
        expect_failure(good.replace("SNAROS P19 IST OK",""),variant)
print("PASS: fatal log parser rejects absent/wrong vector, error, halt, RIP and false success")
