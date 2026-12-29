#!/usr/bin/env python3
"""Wrap the dedicated snarOS FAT32 fixture in a deterministic GPT disk image."""
import os,struct,sys,tempfile,uuid,zlib,shutil
from pathlib import Path
raw,out=map(Path,sys.argv[1:3])
size=raw.stat().st_size
assert size==64*1024**2
start=2048;count=size//512;end=start+count-1;total=end+34
uuid_le=lambda s:uuid.UUID(s).bytes_le
entries=bytearray(128*128)
entries[:16]=uuid_le("ebd0a0a2-b9e5-4433-87c0-68b6b72699c7")
entries[16:32]=uuid_le("8fc44211-6cab-46f3-b105-0f30d9200101")
struct.pack_into("<QQQ",entries,32,start,end,0)
name="snarOS Data".encode("utf-16le");entries[56:56+len(name)]=name
checksum=zlib.crc32(entries)
def header(at,other,table):
    b=bytearray(512)
    struct.pack_into("<8sIIIIQQQQ16sQIII",b,0,b"EFI PART",0x10000,92,0,0,at,other,34,end,
        uuid_le("8fc44211-6cab-46f3-b105-0f30d9200100"),table,128,128,checksum)
    struct.pack_into("<I",b,16,zlib.crc32(b[:92]))
    return b
mbr=bytearray(512)
struct.pack_into("<B3sB3sII",mbr,446,0,b"\x00\x02\x00",0xee,b"\xff\xff\xff",1,total-1)
mbr[510:]=b"\x55\xaa"
out.parent.mkdir(parents=True,exist_ok=True)
fd,tmp=tempfile.mkstemp(dir=out.parent,prefix=".gpt-data-")
try:
    with os.fdopen(fd,"w+b") as f:
        f.truncate(total*512)
        def put(sector,data):f.seek(sector*512);f.write(data)
        put(0,mbr);put(1,header(1,total-1,2));put(2,entries)
        f.seek(start*512)
        with raw.open("rb") as src:shutil.copyfileobj(src,f,1024*1024)
        # BPB_HiddSec is the partition's starting LBA (both boot-sector copies).
        for sector in (start,start+6):
            f.seek(sector*512+28);f.write(struct.pack("<I",start))
        put(total-33,entries);put(total-1,header(total-1,1,total-33))
    os.replace(tmp,out)
finally:Path(tmp).unlink(missing_ok=True)
print("PHASE 41 GPT DATA IMAGE READY")
