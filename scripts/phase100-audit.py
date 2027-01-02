"""Verify that the new user ELF survives the complete kernel link."""
from pathlib import Path
import struct
import sys
build=Path(sys.argv[1])
data=(build/'user/flow100.elf').read_bytes()
def require(value):
    if not value:
        raise SystemExit("Phase 100 ELF audit failed")
require(data[:7]==b'\x7fELF\x02\x01\x01' and data in (build/'kernel64.elf').read_bytes())
kind,machine,version,entry,off=struct.unpack_from('<HHIQQ',data,16)
require((kind,machine,version)==(2,62,1))
require(struct.unpack_from('<HH',data,54)==(56,3))
for i,flags in enumerate((5,4,6)):
    kind,perm,pos,va,_,files,mem,align=struct.unpack_from('<IIQQQQQQ',data,off+56*i)
    require(kind==1 and perm==flags and align==4096 and (pos|va)%4096==0)
    require(0<files<=mem and pos+files<=len(data))
    require(0x8000001000<=va<va+mem<=0x80001fb000)
    if i==0:
        require(va<=entry<va+files and b'\xcd\x80' in data[pos:pos+files])
print("PHASE 100 FLOW ELF AUDIT PASS")
