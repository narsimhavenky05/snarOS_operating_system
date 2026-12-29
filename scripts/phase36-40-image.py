#!/usr/bin/env python3
"""Deterministic, read-only FAT32 superfloppy fixture. No host disk access."""
import os,struct,sys,tempfile
from pathlib import Path
image,elf=map(Path,sys.argv[1:3])
program=elf.read_bytes()
extra=Path(sys.argv[3]).read_bytes() if len(sys.argv)>3 else b""
if len(extra)>65536:raise SystemExit("Unsupported second ELF length")
if not 0<len(program)<=65536:raise SystemExit("Unsupported demo ELF length")
SECTOR=512;TOTAL=131072;RESERVED=32;FAT=1024;DATA=RESERVED+2*FAT
CLUSTERS=TOTAL-DATA
assert CLUSTERS>=65525 and FAT*128>=CLUSTERS+2
def p16(b,o,x):struct.pack_into("<H",b,o,x)
def p32(b,o,x):struct.pack_into("<I",b,o,x)
boot=bytearray(SECTOR)
boot[:3]=b"\xebX\x90";boot[3:11]=b"SNAROS  "
p16(boot,11,512);boot[13]=1;p16(boot,14,RESERVED);boot[16]=2
boot[21]=0xf8;p16(boot,24,63);p16(boot,26,255)
p32(boot,32,TOTAL);p32(boot,36,FAT);p32(boot,44,2);p16(boot,48,1);p16(boot,50,6)
boot[64]=0x80;boot[66]=0x29;p32(boot,67,0x534e4152)
boot[71:82]=b"SNAROS DATA";boot[82:90]=b"FAT32   ";boot[510:512]=b"\x55\xaa"
info=bytearray(512);p32(info,0,0x41615252);p32(info,484,0x61417272)
p32(info,488,0xffffffff);p32(info,492,0xffffffff);p32(info,508,0xaa550000)
fat=bytearray(FAT*512);p32(fat,0,0x0ffffff8);p32(fat,4,0x0fffffff)
def entry(name,attr,cluster,size=0):
    n,_,ext=name.partition(".")
    out=bytearray(32);out[0:11]=n.ljust(8).encode("ascii")+ext.ljust(3).encode("ascii")
    out[11]=attr;p16(out,20,cluster>>16);p16(out,26,cluster&0xffff);p32(out,28,size)
    return out
def chain(ids):
    for i,c in enumerate(ids):p32(fat,c*4,ids[i+1] if i+1<len(ids) else 0x0fffffff)
def dots(cluster,parent):
    out=bytearray(64);out[:11]=b".          ";out[32:43]=b"..         "
    out[11]=out[43]=0x10;p16(out,26,cluster);p16(out,58,parent)
    return out
readme=b"snarOS storage online.\n"
fragment=bytes(ord("A")+i%26 for i in range(1301))
elf_ids=list(range(16,16+2*((len(program)+511)//512),2))
for c in (2,3,4,5):chain([c])
chain([6,9,7]);chain(elf_ids)
extra_ids=list(range(512,512+(len(extra)+511)//512))
if extra:chain(extra_ids)
root=entry("README.TXT",0x21,5,len(readme))+entry("DOCS",0x10,3)+entry("BIN",0x10,4)
docs=dots(3,0)+entry("CHAIN.TXT",0x21,6,len(fragment))+entry("EMPTY.TXT",0x21,0,0)
bin_dir=dots(4,0)+entry("HELLO.ELF",0x21,elf_ids[0],len(program))
if extra:bin_dir+=entry("FSTEST.ELF",0x21,extra_ids[0],len(extra))
image.parent.mkdir(parents=True,exist_ok=True)
fd,temp=tempfile.mkstemp(prefix=".fat32-",dir=image.parent)
try:
    with os.fdopen(fd,"w+b") as f:
        f.truncate(TOTAL*512)
        def sector(i,b):
            f.seek(i*512);f.write(b)
        def clusters(ids,content):
            for j,c in enumerate(ids):sector(DATA+c-2,content[j*512:(j+1)*512])
        for b in (0,6):sector(b,boot)
        for b in (1,7):sector(b,info)
        sector(RESERVED,fat);sector(RESERVED+FAT,fat)
        clusters([2],root);clusters([3],docs);clusters([4],bin_dir)
        clusters([5],readme);clusters([6,9,7],fragment);clusters(elf_ids,program)
        if extra:clusters(extra_ids,extra)
    os.replace(temp,image)
finally:
    Path(temp).unlink(missing_ok=True)
print("PHASE 36-40 FAT32 DATA IMAGE READY (64 MiB, fragmented files, standalone ELF64)")
