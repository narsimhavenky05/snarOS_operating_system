#!/usr/bin/env python3
"""Check actual separate user PT_LOADs and their embedding into the kernel."""
import struct,sys,subprocess
from pathlib import Path
build=Path(sys.argv[1])
user=build/'user/hello.elf';data=user.read_bytes()
def require(ok,msg):
    if not ok:raise SystemExit('PHASE 31-35 AUDIT FAIL: '+msg)
require(data[:7]==b'\x7fELF\x02\x01\x01','ELF64 LE')
typ,machine,version,entry,off=struct.unpack_from('<HHIQQ',data,16)
require((typ,machine,version)==(2,62,1),'ET_EXEC x86-64')
require(0x8000001000<=entry<0x8000200000,'entry user range')
ents,n=struct.unpack_from('<HH',data,54)
require(ents==56 and n==3,'three load segments')
flags=[]
for i in range(n):
    kind,fl,pos,va,pa,fs,ms,align=struct.unpack_from('<IIQQQQQQ',data,off+i*ents)
    require(kind==1 and align==4096 and pos%4096==va%4096==0 and fs<=ms and pos+fs<=len(data),'load segment')
    require(0x8000001000<=va<=va+ms<=0x80001fb000,'user range')
    flags.append(fl)
require(flags==[5,4,6],'RX,R,RW')
require(data in (build/'kernel64.elf').read_bytes(),'exact executable embedded')
asm=subprocess.check_output(['objdump','-d',str(user)],text=True)
require('int    $0x80' in asm,'int 0x80 ABI')
print('PHASE 31-35 USER ELF AUDIT PASS (standalone ELF64, RX/R/RW, kernel embedding, int 0x80)')
