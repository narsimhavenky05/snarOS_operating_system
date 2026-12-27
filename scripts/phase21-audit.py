#!/usr/bin/env python3
import re, struct, subprocess, sys
from pathlib import Path
p=Path(sys.argv[1])/"kernel64.elf"
d=p.read_bytes()
off=struct.unpack_from("<Q",d,32)[0]
size,count=struct.unpack_from("<HH",d,54)
loads=[struct.unpack_from("<IIQQQQQQ",d,off+i*size) for i in range(count)]
loads=sorted([x for x in loads if x[0]==1],key=lambda x:x[3])
assert [x[1] for x in loads]==[5,4,6],"RX/R/RW ELF segments required"
symbols={}
for row in subprocess.check_output(["nm","-S","--defined-only",str(p)],text=True).splitlines():
    a=row.split()
    if len(a)==4:symbols[a[-1]]=(int(a[0],16),int(a[1],16))
    elif len(a)==3:symbols[a[-1]]=(int(a[0],16),0)
for i,name in enumerate(("__kernel_text_start","__kernel_rodata_start","__kernel_data_start")):
    assert symbols[name][0]==loads[i][3] and not loads[i][3]%4096
end=symbols["__kernel_end"][0]
assert end==(loads[2][3]+loads[2][6]+4095)&~4095
address,length=symbols["table_pool"]
assert address%4096==0 and length==512*4096
assert loads[2][3]+loads[2][5]<=address and address+length<=loads[2][3]+loads[2][6]
asm=subprocess.check_output(["objdump","-d",str(p)],text=True)
for name in ("__kernel_text_start","__kernel_rodata_start","__kernel_data_start","__kernel_end",
             "vmm64_read_fault","vmm64_read_resume","vmm64_write_fault","vmm64_write_resume","vmm64_nx_resume"):
    # Some labels share an address with another symbol; resolve by the actual target.
    addr=symbols[name][0]
    assert re.search(r"\blea[q]?\s+[^#]*\(%rip\)[^#]*#\s*"+format(addr,"x")+r"\s+<",asm),name
assert "invlpg" in asm and re.search(r"mov\s+%r\w+,%cr3",asm),"TLB/CR3 instructions"
print("PHASE 21 VMM BINARY AUDIT PASS (RX/R/RW, reserved aligned table pool, RIP-relative recovery, CR3/INVLPG)")
