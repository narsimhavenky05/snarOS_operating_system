#!/usr/bin/env python3
import re, subprocess, sys
from pathlib import Path
p=Path(sys.argv[1])/"kernel64.elf"
symbols={}
for row in subprocess.check_output(["nm","--defined-only",str(p)],text=True).splitlines():
    a=row.split()
    if len(a)==3:symbols[a[-1]]=int(a[0],16)
for name in ("kmalloc","kfree","kcalloc","krealloc","vmm64_heap_extend","vmm64_map_lapic",
             "apic64_initialize","apic64_self_test","apic64_handle_irq"):
    assert name in symbols,name
asm=subprocess.check_output(["objdump","-d",str(p)],text=True)
for name in ("grow","lapic_read","lapic_write"):
    assert re.search(r"\blea[q]?\s+[^#]*\(%rip\)[^#]*#\s*"+format(symbols[name],"x")+r"\s+<",asm),name
for op in ("sti","cli","rdmsr","wrmsr"):
    assert re.search(r"\b"+op+r"\b",asm),op
assert re.search(r"int\s+\$0xff",asm)
print("PHASE 22-23 BINARY AUDIT PASS (heap/APIC symbols, RIP-relative callbacks, IRQ/MSR instructions)")
