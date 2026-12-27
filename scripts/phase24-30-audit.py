#!/usr/bin/env python3
import subprocess,sys,re
from pathlib import Path
elf=Path(sys.argv[1])/"kernel64.elf"
symbols=subprocess.check_output(["nm","--defined-only",str(elf)],text=True)
for name in ("acpi64_parse","platform64_init","timer64_prepare","task64_schedule","vmm64_task_stack","vmm64_task_release","sem64_wait","mutex64_lock","keyboard64_irq","shell64_run"):
    assert re.search(r"\b"+name+r"$",symbols,re.M),name
dis=subprocess.check_output(["objdump","-d",str(elf)],text=True)
assert re.search(r"call\s+[^\n]*<cpu64_dispatch>\n[^\n]*mov\s+%rax,%rsp",dis),"ISR must restore returned frame"
for label in ("task_trampoline","worker_a","worker_b","firmware_read"):
    assert re.search(r"lea\s+[^\n]*\(%rip\)[^\n]*<"+label+r">",dis),"missing runtime "+label
print("PHASE 24-30 BINARY AUDIT PASS (RIP-relative task entries, returned ISR frame, linked subsystems)")
