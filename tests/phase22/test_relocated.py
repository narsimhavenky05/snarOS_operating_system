"""Execute linked nonprivileged heap and APIC cores at two relocated bases."""
import ctypes as c
from pathlib import Path
import runpy
h=runpy.run_path(str(Path(__file__).resolve().parents[1]/"phase20/test_relocated.py"))
U=c.c_size_t
Grow=c.CFUNCTYPE(c.c_int,c.c_void_p,U,U)
Read=c.CFUNCTYPE(c.c_uint32,c.c_void_p,c.c_uint)
Write=c.CFUNCTYPE(None,c.c_void_p,c.c_uint,c.c_uint32)
class Heap(c.Structure):
    _fields_=[("base",c.c_void_p),("capacity",U),("committed",U),("grow",Grow),("ctx",c.c_void_p)]
class Bus(c.Structure):
    _fields_=[("read",Read),("write",Write),("ctx",c.c_void_p),("x2",c.c_int)]
def test(base):
    def fn(name,restype,*args):return c.CFUNCTYPE(restype,*args)(base+h["symbols"][name])
    init=fn("heap64_init",c.c_int,c.POINTER(Heap),c.c_void_p,U,Grow,c.c_void_p)
    alloc=fn("heap64_alloc",c.c_void_p,c.POINTER(Heap),U)
    realloc=fn("heap64_realloc",c.c_void_p,c.POINTER(Heap),c.c_void_p,U)
    free=fn("heap64_free",c.c_int,c.POINTER(Heap),c.c_void_p)
    raw=c.create_string_buffer(131072+4095); aligned=(c.addressof(raw)+4095)&~4095
    @Grow
    def grow(ctx,off,n):
        assert off+n<=131072;c.memset(aligned+off,0,n);return 1
    heap=Heap();assert init(c.byref(heap),aligned,131072,grow,None)
    a=alloc(c.byref(heap),113);b=alloc(c.byref(heap),291);assert a and b
    c.memset(a,77,113);q=realloc(c.byref(heap),a,35000);assert q and c.string_at(q,113)==bytes([77])*113
    assert free(c.byref(heap),b) and free(c.byref(heap),q) and not free(c.byref(heap),q)
    regs={0x30:0x50014}
    @Read
    def rd(ctx,r):return regs.get(r,0)
    @Write
    def wr(ctx,r,v):
        regs[r]=v
        if r in (0x300,0x3f0):regs[0x170]=2
        if r==0xb0:regs[0x170]=0
    bus=Bus(rd,wr,None,0)
    configure=fn("apic64_configure",c.c_int,c.POINTER(Bus))
    send=fn("apic64_send_self",c.c_int,c.POINTER(Bus))
    ack=fn("apic64_acknowledge",c.c_int,c.POINTER(Bus),c.c_uint)
    assert configure(c.byref(bus)) and send(c.byref(bus)) and ack(c.byref(bus),0xe1)
m1,b1=h["load"]();m2,b2=h["load"]()
try:
    assert b1!=b2;test(b1);test(b2)
finally:m1.close();m2.close()
print("PASS: actual linked heap and APIC core at two nonzero runtime bases")
