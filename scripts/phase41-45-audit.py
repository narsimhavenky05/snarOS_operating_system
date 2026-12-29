#!/usr/bin/env python3
import re,subprocess,sys
from pathlib import Path
build=Path(sys.argv[1]);elf=build/"kernel64.elf"
nm=subprocess.check_output(["nm","--defined-only",str(elf)],text=True)
for name in ("partition64_find","block64_write","block64_flush","vq64_submit_op","vq64_finish_op",
             "fat64_write_file","fat64_mkdir","fat64_remove","vfs64_resolve","vfs64_write",
             "fd64_syscall","fd64_reap","user64_copy_to","storage64_mutate"):
    assert re.search(r"\b"+name+r"$",nm,re.M),name
dis=subprocess.check_output(["objdump","-d",str(elf)],text=True)
for name in ("write_sector","flush_disk"):
    assert re.search(r"lea\s+[^\n]*\(%rip\)[^\n]*<"+name+r">",dis),name
print("PHASE 41-45 WRITABLE STORAGE BINARY AUDIT PASS")
