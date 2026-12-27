#!/usr/bin/env python3
"""Ensure both full PMM bitmaps live in reserved zero-filled kernel storage."""
import struct, subprocess, sys
from pathlib import Path

def require(ok,message):
    if not ok:raise SystemExit("PHASE 20 PMM AUDIT FAIL: "+message)

def audit(path):
    data=path.read_bytes()
    require(data[:6]==b"\x7fELF\x02\x01","ELF64")
    phoff=struct.unpack_from("<Q",data,32)[0]
    ents,count=struct.unpack_from("<HH",data,54)
    segments=[struct.unpack_from("<IIQQQQQQ",data,phoff+i*ents) for i in range(count)]
    symbols=subprocess.check_output(["nm","-S","--defined-only",str(path)],text=True)
    rows=[line.split() for line in symbols.splitlines()]
    regions=[]
    for name in ("eligible","allocated"):
        matches=[r for r in rows if len(r)==4 and r[-1]==name]
        require(len(matches)==1,"unique bitmap symbol "+name)
        addr,size=int(matches[0][0],16),int(matches[0][1],16)
        require(size==2*1024*1024 and addr%4096==0,"64 GiB geometry and alignment "+name)
        require(any(kind==1 and flags==6 and va+filesz<=addr and addr+size<=va+memsz
            for kind,flags,_,va,_,filesz,memsz,_ in segments),"bitmap not in RW zero-fill span "+name)
        regions.append((addr,addr+size))
    require(regions[0][1]<=regions[1][0] or regions[1][1]<=regions[0][0],"overlapping bitmaps")
    print("PHASE 20 PMM BINARY AUDIT PASS (two aligned 2 MiB BSS bitmaps, loader-owned RW span)")
if __name__=="__main__":audit(Path(sys.argv[1])/"kernel64.elf")
