#!/usr/bin/env python3
"""Structural audit of a freestanding ELF64 image and its PE32+ UEFI container."""
import struct
import sys
from pathlib import Path

def need(ok, message):
    if not ok:
        raise SystemExit("PHASE 18 AUDIT FAIL: " + message)

def unpack(fmt, data, off):
    need(0 <= off <= len(data)-struct.calcsize(fmt), "truncated binary")
    return struct.unpack_from(fmt, data, off)

def main(build):
    elf=(build/"kernel64.elf").read_bytes()
    pe=(build/"esp/EFI/BOOT/BOOTX64.EFI").read_bytes()
    need(elf[:7]==b"\x7fELF\x02\x01\x01","ELF64 little endian")
    v=unpack("<HHIQQQIHHHHHH",elf,16)
    typ,machine,version,entry,phoff,shoff,_,ehsize,phsize,phnum,shsize,shnum,_=v
    need((typ,machine,version,ehsize,phsize,shsize)==(2,62,1,64,56,64),"ELF contract")
    need(0<phnum<=32 and shnum>0,"header count")
    load=[]
    for i in range(phnum):
        kind,flags,off,va,pa,fs,ms,align=unpack("<IIQQQQQQ",elf,phoff+i*phsize)
        if kind in (0,0x6474e551):continue
        need(kind==1 and align==4096 and va==pa and va%4096==0 and off%4096==0 and 0<ms and fs<=ms and off+fs<=len(elf) and va+ms<=16*1024*1024 and flags in (4,5,6),"load region")
        end=(va+ms+4095)&~4095
        need(all(end<=lo or va>=hi for lo,hi,*_ in load),"overlapping pages")
        load.append((va,end,flags,fs))
    need(load and min(x[0] for x in load)==0 and any(f&1 and lo<=entry<lo+fs for lo,_,f,fs in load),"ELF entry file-backed")
    need(any(f==6 for _,_,f,_ in load),"RW segment")
    for i in range(shnum):
        _,typ,*rest=unpack("<IIQQQQIIQQ",elf,shoff+i*shsize)
        need(typ not in (4,9,6,11),"runtime relocations/dynamic sections forbidden")
    need(pe[:2]==b"MZ","DOS header")
    (nt,)=unpack("<I",pe,0x3c)
    need(pe[nt:nt+4]==b"PE\0\0","PE signature")
    machine,nsec,_,_,_,optsize,chars=unpack("<HHIIIHH",pe,nt+4)
    opt=nt+24
    need(machine==0x8664 and 0<nsec<=32 and optsize>=240 and not chars&1,"PE x64, relocatable")
    need(unpack("<H",pe,opt)[0]==0x20b and unpack("<H",pe,opt+68)[0]==10,"PE32+ EFI application")
    entry_rva=unpack("<I",pe,opt+16)[0]
    imagebase=unpack("<Q",pe,opt+24)[0]
    need(unpack("<I",pe,opt+108)[0]>=16,"PE directory count")
    imp=unpack("<II",pe,opt+112+8)
    reloc=unpack("<II",pe,opt+112+5*8)
    sec=[]
    for i in range(nsec):
        at=opt+optsize+i*40
        name=pe[at:at+8].rstrip(b"\0")
        vs,va,rs,ro=unpack("<IIII",pe,at+8)
        flags=unpack("<I",pe,at+36)[0]
        need(ro+rs<=len(pe),"PE section raw bounds")
        need(not (flags&0x20000000 and flags&0x80000000),"PE writable executable")
        sec.append((name,vs,va,rs,ro,flags))
    def offset(rva,size):
        for _,_,va,rs,ro,_ in sec:
            if va<=rva and rva+size<=va+rs:return ro+rva-va
        need(False,"invalid PE RVA")
    need(any(va<=entry_rva<va+vs and flags&0x20000000 for _,vs,va,_,_,flags in sec),"PE executable entry")
    if imp[0]:
        need(imp[1]>=20 and pe[offset(imp[0],20):offset(imp[0],20)+20]==bytes(20),"unexpected imports")
    need(reloc[0] and reloc[1]>=12,"missing base relocations")
    at=offset(*reloc); limit=at+reloc[1]; correct=0
    while at<limit:
        page,size=unpack("<II",pe,at)
        need(size>=8 and size%2==0 and at+size<=limit,"reloc block")
        for pos in range(at+8,at+size,2):
            val=unpack("<H",pe,pos)[0]
            if val>>12==0:continue
            need(val>>12==10,"not DIR64 relocation")
            target=offset(page+(val&4095),8)
            if unpack("<Q",pe,target)[0]==imagebase+entry_rva:correct+=1
        at+=size
    need(correct>=1,"missing entry relocation probe")
    need(pe.count(elf)==1,"embedded ELF must match independently linked kernel")
    print("PHASE 18 BINARY AUDIT PASS (ELF64, PE32+, embedded kernel, DIR64)")
if __name__=="__main__":
    main(Path(sys.argv[1]))
