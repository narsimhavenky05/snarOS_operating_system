#!/usr/bin/env python3
"""Decode the actual linked ISR entry bytes, not only the source macro."""
import re, struct, subprocess, sys
from pathlib import Path

def require(condition,message):
    if not condition:raise SystemExit("PHASE 19 ISR AUDIT FAIL: "+message)

def audit(path):
    data=path.read_bytes()
    require(data[:6]==b"\x7fELF\x02\x01","ELF64")
    phoff=struct.unpack_from("<Q",data,32)[0]
    ents,count=struct.unpack_from("<HH",data,54)
    segments=[struct.unpack_from("<IIQQQQQQ",data,phoff+i*ents) for i in range(count)]
    def get(addr,size,executable=True):
        for kind,flags,off,va,_,fs,_,_ in segments:
            if kind==1 and (flags&1 if executable else flags in (4,5)) and va<=addr and addr+size<=va+fs:
                return data[off+addr-va:off+addr-va+size]
        raise SystemExit(f"PHASE 19 ISR AUDIT FAIL: not file-backed RX: {addr:#x}")
    symbols=subprocess.check_output(["nm","-S","--defined-only",str(path)],text=True)
    rows=[line.split() for line in symbols.splitlines()]
    match=[r for r in rows if len(r)==4 and r[-1]=="cpu64_isr_offsets"]
    require(len(match)==1 and int(match[0][1],16)==1024,"256 signed offsets")
    base=int(match[0][0],16)
    offsets=struct.unpack("<256i",get(base,1024,False))
    require(len(set(offsets))==256,"all vector stubs distinct")
    with_error={8,10,11,12,13,14,17,21,29,30}
    def push(addr):
        op=get(addr,1)[0]
        if op==0x6a:return struct.unpack("<b",get(addr+1,1))[0],addr+2
        if op==0x68:return struct.unpack("<i",get(addr+1,4))[0],addr+5
        raise SystemExit(f"PHASE 19 ISR AUDIT FAIL: push at {addr:#x}")
    common=set()
    for vector,offset in enumerate(offsets):
        addr=base+offset
        if vector not in with_error:
            value,addr=push(addr)
            require(value==0,f"vector {vector} synthetic error")
        value,addr=push(addr)
        require(value==vector,f"vector {vector} value")
        op=get(addr,1)[0]
        if op==0xeb:target=addr+2+struct.unpack("<b",get(addr+1,1))[0]
        elif op==0xe9:target=addr+5+struct.unpack("<i",get(addr+1,4))[0]
        else:raise SystemExit(f"PHASE 19 ISR AUDIT FAIL: vector {vector} jump")
        common.add(target)
    require(len(common)==1,"all stubs converge")
    entry=common.pop()
    # Explicit machine-code prefix/suffix: 15 push/pop pairs, CLD, IRETQ.
    push_all=bytes.fromhex("50 51 52 53 55 56 57 41 50 41 51 41 52 41 53 41 54 41 55 41 56 41 57 fc")
    pop_all=bytes.fromhex("41 5f 41 5e 41 5d 41 5c 41 5b 41 5a 41 59 41 58 5f 5e 5d 5b 5a 59 58 48 83 c4 10 48 cf")
    require(get(entry,len(push_all))==push_all,"save frame and CLD")
    body=get(entry+len(push_all),len(pop_all)+18)
    require(pop_all in body,"restore frame, drop vector/error, IRETQ")
    # Validate the actual linked instructions, not only relocation sections.
    # The zero-based ET_EXEC has no runtime relocator: GOTPCRELX relaxation
    # to an absolute immediate breaks comparison against a runtime RIP.
    dispatch=subprocess.check_output(
        ["objdump","-d","--disassemble=cpu64_dispatch",str(path)],text=True)
    for label in ("cpu64_probe_resume","cpu64_ist_resume"):
        matching=[line for line in dispatch.splitlines()
            if re.search(r"\blea[q]?\s+[^#]*\(%rip\)[^#]*#\s*[0-9a-fA-F]+\s+<"+label+r">\s*$",line)]
        require(len(matching)==1,"missing RIP-relative recovery address: "+label)
    print("PHASE 19 RECOVERY ADDRESS AUDIT PASS (both resume labels RIP-relative)")
    print("PHASE 19 ISR AUDIT PASS (256 stubs, error normalization, GPR save/restore, IRETQ)")
if __name__=="__main__":audit(Path(sys.argv[1])/"kernel64.elf")
