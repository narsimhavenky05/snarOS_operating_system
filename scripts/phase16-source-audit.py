#!/usr/bin/env python3
"""Create a navigation inventory, not a formal security verifier."""
import hashlib
import json
from pathlib import Path
import re
import subprocess

patterns = {
    "inline_cpu_or_io": r"__asm__|\b(?:cli|sti|hlt|iret[dq]?|lgdt|lidt|invlpg|cr[034])\b",
    "address_width_assumptions": r"__UINTPTR_TYPE__|sizeof\(void\s*\*\)|\b(?:physical_address|virtual_address|phys_addr|virt_addr)\b",
    "literal_addresses": r"\b0x[0-9A-Fa-f]{4,}\b",
    "concurrency_and_ownership": r"\b(?:task_irq_save|task_irq_restore|memory_lock|memory_unlock|task_preempt_disable|task_preempt_enable|task_wait_locked|pmm_alloc_frame|pmm_free_frame|kmalloc|kfree)\b",
}
files = sorted(p for folder in ("boot", "kernel", "arch") for p in Path(folder).rglob("*")
               if p.is_file() and p.suffix in (".c", ".h", ".asm", ".s", ".inc", ".mk"))
files += [Path("linker.ld"), Path("Makefile")]
report = {"commit": subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip(),
          "note": "Regex candidates for manual review, including comments; not proven bugs.",
          "files": []}
for path in files:
    data = path.read_bytes()
    lines = data.decode(errors="replace").splitlines()
    item = {"path": str(path), "sha256": hashlib.sha256(data).hexdigest(), "lines": len(lines)}
    for name, pattern in patterns.items():
        item[name] = [i for i, line in enumerate(lines, 1) if re.search(pattern, line, re.I)]
    report["files"].append(item)
print(json.dumps(report, indent=2))
