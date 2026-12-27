"""Run actual linked pure VMM code, relocated at two arbitrary addresses."""
import ctypes as c
import runpy
from pathlib import Path
h=runpy.run_path(str(Path(__file__).resolve().parents[1]/"phase20/test_relocated.py"))
U=h["U"]
class V(c.Structure):
    _fields_=[("pool",c.POINTER(U)),("physical",U),("mask",U),("capacity",c.c_uint),("used",c.c_uint),("busy",c.c_uint8*512)]
def test(base):
    def func(name,*args):return c.CFUNCTYPE(c.c_int,*args)(base+h["symbols"][name])
    init=func("vmm64_init",c.POINTER(V),c.POINTER(U),U,c.c_uint,c.c_uint)
    map_=func("vmm64_map",c.POINTER(V),U,U,U,U)
    unmap=func("vmm64_unmap",c.POINTER(V),U,c.POINTER(U))
    translate=func("vmm64_translate",c.POINTER(V),U,c.POINTER(U),c.POINTER(U),c.POINTER(U))
    v=V();pool=c.create_string_buffer(16*4096+4095)
    aligned=(c.addressof(pool)+4095)&~4095
    assert init(c.byref(v),c.cast(aligned,c.POINTER(U)),0x100000000,16,48)
    va=0xffff800000000000;pa=0x100001000;flags=0x8000000000000002
    assert map_(c.byref(v),va,pa,4096,flags)
    p,f,n=U(),U(),U()
    assert translate(c.byref(v),va+55,c.byref(p),c.byref(f),c.byref(n))
    assert (p.value,f.value,n.value)==(pa+55,flags,4096)
    assert unmap(c.byref(v),va,c.byref(p)) and p.value==pa and v.used==1
m1,b1=h["load"]();m2,b2=h["load"]()
try:
    assert b1!=b2
    test(b1);test(b2)
finally:m1.close();m2.close()
print("PASS: actual linked VMM core executes at two nonzero runtime bases")
