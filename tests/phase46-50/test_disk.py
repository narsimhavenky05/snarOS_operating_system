import sys,tempfile,struct
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'scripts'))
sys.dont_write_bytecode=True
import phase46_disk as d
template=Path(sys.argv[1])/'snarOS-data.img'
b=d.read_image(template)
print(d.validate(b,b))
mutated=d.read_image(template.parent/"host/mutated.img")
print(d.validate(mutated,b))
bad=bytearray(mutated)
start=d.DATA*512
pos=next(k for k in range(start,start+512,32) if bad[k+11]==15 and bad[k]!=229)
bad[pos+13]^=1
try:d.validate(bad,b)
except ValueError as err:assert "VFAT" in str(err)
else:raise AssertionError("bad long name checksum accepted")
x=bytearray(b)
def reject():
    try:d.validate(x,b)
    except ValueError:return
    raise AssertionError("damaged disk accepted")
def fat(c,v):
    for copy in range(2):struct.pack_into("<I",x,(d.FIRST+32+1024*copy)*512+c*4,v)
for offset in [512, (d.FIRST+32)*512+7, d.DATA*512+26, (d.DATA+1)*512+58]:
    x[offset]^=1;reject();x[offset]^=1
for c,v in [(1,0x7ffffff),(6,6),(6,5),(6,0xfffffff),(1000,0xfffffff)]:
    fat(c,v);reject();x[:]=b
with tempfile.TemporaryDirectory() as tmp:
    disk=Path(tmp)/'test.img';disk.write_bytes(b)
    with d.locked(disk):
        d.checkpoint(disk,template)
        try:
            with d.locked(disk):raise AssertionError("concurrent writer permitted")
        except BlockingIOError:pass
    fat(1,0x7ffffff);disk.write_bytes(x)
    try:d.checkpoint(disk,template)
    except ValueError:pass
    else:raise AssertionError("dirty snapshot accepted")
    d.recover(disk,template)
    assert disk.read_bytes()==x and disk.with_suffix('.recovered.img').read_bytes()==b
    try:d.recover(disk,template)
    except ValueError:pass
    else:raise AssertionError("overwrote recovery file")
print("PHASE 46-50 HOST STORAGE PASS")
