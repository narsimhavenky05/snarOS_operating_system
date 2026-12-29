#!/usr/bin/env python3
import re,subprocess,sys
from pathlib import Path
elf=Path(sys.argv[1])/"kernel64.elf"
nm=subprocess.check_output(["nm","--defined-only",str(elf)],text=True)
for name in ("pci64_scan","pci64_virtio_caps","virtio64_init","vq64_submit","vq64_finish","block64_read",
             "fat64_mount","fat64_lookup","fat64_read_file","vfs64_mount","storage64_boot","storage64_run"):
    assert re.search(r"\b"+name+r"$",nm,re.M),name
dis=subprocess.check_output(["objdump","-d",str(elf)],text=True)
for name in ("pci64_config_read","find_device","read_sector","check_root","print_node"):
    assert re.search(r"lea\s+[^\n]*\(%rip\)[^\n]*<"+name+r">",dis),"not runtime relative: "+name
assert re.search(r"<vq64_submit>:",dis)
print("PHASE 36-40 STORAGE BINARY AUDIT PASS (linked PCI, split queue, FAT32, VFS and runtime callback addresses)")
