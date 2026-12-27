#!/usr/bin/env python3
"""Execute the actual linked nonprivileged PMM code at two runtime bases.
No firmware, CPU privilege transitions, port IO or physical memory writes.
"""
import ctypes as c
import mmap
from pathlib import Path
import struct
import subprocess
import sys

U=c.c_uint64
P=4096
class State(c.Structure):
    _fields_=[("eligible",c.POINTER(U)),("allocated",c.POINTER(U)),
        ("limit_frames",U),("scan_frames",U),("words",U),("managed_frames",U),
        ("allocated_frames",U),("ready",c.c_int)]
class Boot(c.Structure):
    _fields_=[("magic",U),("version",c.c_uint32),("size",c.c_uint32),
        ("flags",U),("kernel_base",U),("kernel_size",U),("stack_base",U),("stack_size",U),
        ("map_base",U),("map_size",U),("map_capacity",U),("descriptor_size",U),
        ("descriptor_version",c.c_uint32),("reserved",c.c_uint32),
        ("fb_base",U),("fb_size",U),("width",c.c_uint32),("height",c.c_uint32),
        ("stride",c.c_uint32),("pixel_format",c.c_uint32),("rsdp",U)]
assert c.sizeof(Boot)==136
assert c.sizeof(State)==64
file=Path(sys.argv[1])
data=file.read_bytes()
assert data[:6]==b"\x7fELF\x02\x01"
phoff=struct.unpack_from("<Q",data,32)[0]
ents,count=struct.unpack_from("<HH",data,54)
segments=[struct.unpack_from("<IIQQQQQQ",data,phoff+i*ents) for i in range(count)]
loads=[s for s in segments if s[0]==1]
span=max((s[3]+s[6]+P-1)&~(P-1) for s in loads)
assert 0<span<=16*1024**2
symbols={}
for line in subprocess.check_output(["nm","--defined-only",str(file)],text=True).splitlines():
    parts=line.split()
    if len(parts)==3:symbols[parts[2]]=int(parts[0],16)
libc=c.CDLL(None,use_errno=True)
protect=libc.mprotect
protect.argtypes=(c.c_void_p,c.c_size_t,c.c_int)
protect.restype=c.c_int
def load():
    m=mmap.mmap(-1,span,prot=mmap.PROT_READ|mmap.PROT_WRITE)
    base=c.addressof(c.c_char.from_buffer(m))
    for _,flags,off,va,_,fs,ms,_ in loads:
        assert va%P==0 and fs<=ms and va+ms<=span
        m[va:va+fs]=data[off:off+fs]
        protection=(mmap.PROT_READ|(mmap.PROT_WRITE if flags&2 else 0)|
                    (mmap.PROT_EXEC if flags&1 else 0))
        assert protect(base+va,(ms+P-1)&~(P-1),protection)==0
    return m,base
def test(base):
    def func(name,ret,*args):
        return c.CFUNCTYPE(ret,*args)(base+symbols[name])
    init=func("pmm64_boot_init",c.c_int,c.POINTER(Boot))
    get=func("pmm64_boot_state",c.POINTER(State))
    managed=func("pmm64_is_managed",c.c_int,c.POINTER(State),U)
    alloc=func("pmm64_alloc",c.c_int,c.POINTER(State),U,U,U,c.POINTER(U))
    free=func("pmm64_free",c.c_int,c.POINTER(State),U,U)
    check=func("pmm64_check",c.c_int,c.POINTER(State))
    # 16 MiB synthetic conventional pool with explicit embedded reservations.
    raw=c.create_string_buffer(struct.pack("<IIQQQQQ",7,0,0,0,4096,0,0))
    b=Boot()
    b.flags=3;b.kernel_base=2*1024**2;b.kernel_size=5*1024**2
    b.stack_base=8*1024**2;b.stack_size=16*P
    b.map_base=c.addressof(raw);b.map_size=48;b.map_capacity=48;b.descriptor_size=48
    b.descriptor_version=1;b.fb_base=9*1024**2+1;b.fb_size=P
    assert init(c.byref(b))
    state=get()
    assert state and base<=c.addressof(state.contents)<base+span
    for ptr in (state.contents.eligible,state.contents.allocated):
        addr=c.addressof(ptr.contents)
        assert base<=addr and addr+2*1024**2<=base+span and addr%P==0
    assert not managed(state,0)
    assert not managed(state,b.kernel_base) and not managed(state,b.kernel_base+b.kernel_size-P)
    assert not managed(state,b.stack_base) and not managed(state,9*1024**2+P)
    assert managed(state,1024**2)
    expected=4096-256-1280-16-2
    assert state.contents.managed_frames==expected and check(state)
    out=U()
    assert alloc(state,8,8,0,c.byref(out)) and out.value==1024**2
    assert state.contents.allocated_frames==8 and free(state,out.value,8) and check(state)
    assert state.contents.allocated_frames==0
    # Invalid boot map must not leave an apparently initialized old allocator.
    b.descriptor_version=2
    assert not init(c.byref(b)) and not get()

m1,b1=load()
m2,b2=load()
try:
    assert b1!=b2
    test(b1);test(b2)
    print("PASS: actual linked PMM executes at two nonzero runtime bases; protected ranges and bitmap pointers verified")
finally:
    m1.close();m2.close()
