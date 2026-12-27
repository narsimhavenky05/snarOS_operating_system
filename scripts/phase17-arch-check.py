#!/usr/bin/env python3
"""Check target selection/build boundaries and redundant BIOS constants.
Not a full portability/security proof and not an emulator."""
from pathlib import Path
import re

def need(ok, reason):
    if not ok:
        raise SystemExit("ARCH CHECK FAIL: " + reason)

root = Path(__file__).resolve().parent.parent
base = root / "arch/i686"
for file in ("entry.asm", "isr.asm", "context.s", "vmm.c", "interrupts.c", "pic.c", "target.mk"):
    need((base / file).is_file(), "missing target backend " + file)
    need(not (root / "kernel" / file).exists(), "legacy source still in generic kernel " + file)
for name in ("types", "cpu", "interrupt", "context", "memory", "boot", "io", "timer", "atomic", "irq", "console"):
    need((base / "include/arch" / (name + ".h")).is_file(), "missing interface " + name)
for path in (root / "kernel").iterdir():
    if path.suffix in (".c", ".h"):
        src = path.read_text()
        need(not re.search(r"\b(?:__asm__|__asm|asm)\s*(?:volatile\s*)?\(", src),
             "raw assembly in " + path.name)
        need(not re.search(r"\b0x(?:b8000|10000|80000|90000|5000)u?\b", src, re.I),
             "legacy physical address in " + path.name)
        need(not re.search(r'#\s*include\s*["<][^">]*arch/i686/', src),
             "generic kernel hardcodes backend path in " + path.name)
memory = (base / "include/arch/memory.h").read_text()
layout = (root / "boot/layout.inc").read_text()
def c(name):
    m = re.search(r"^#define\s+" + re.escape(name) + r"\s+(0x[\da-f]+|\d+)u*(?:ll)?\s*$", memory, re.I | re.M)
    need(m, "missing numeric layout constant " + name)
    return int(m.group(1), 0)
def asm(name):
    m = re.search(r"^\.equ\s+" + name + r",\s*(0x[\da-f]+|\d+)\s*$", layout, re.I | re.M)
    need(m, "missing BIOS layout constant " + name)
    return int(m.group(1), 0)
for a,b in (("ARCH_BOOT_MAP_ADDRESS","MAP_ADDR"), ("ARCH_STAGE2_ADDRESS","STAGE2_ADDR"),
            ("ARCH_KERNEL_LOAD","KERNEL_ADDR"), ("ARCH_KERNEL_LIMIT","KERNEL_LIMIT"),
            ("ARCH_ROOT_STACK_TOP","STACK_TOP")):
    need(c(a) == asm(b), f"C/BIOS address mismatch: {a}")
need(c("ARCH_ROOT_STACK_LOW") == c("ARCH_KERNEL_LIMIT"), "stack/kernel boundary")
need(c("ARCH_BOOT_MAP_END") - c("ARCH_BOOT_MAP_ADDRESS") == c("ARCH_PAGE_SIZE"), "boot map page")
need(c("ARCH_STAGE2_END") - c("ARCH_STAGE2_ADDRESS") == c("ARCH_PAGE_SIZE"), "stage 2 GDT page")
link = (root / "linker.ld").read_text()
need(re.search(r"\.\s*=\s*" + hex(c("ARCH_KERNEL_LOAD")) + r"\s*;", link, re.I),
     "linker entry layout mismatch")
need(re.search(r"__kernel_end\s*<=\s*" + hex(c("ARCH_KERNEL_LIMIT")), link, re.I),
     "linker window assertion mismatch")
print("PHASE 17 ARCHITECTURE CHECK PASS (i686 reference only)")
