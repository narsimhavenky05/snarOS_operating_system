"""Offline structural check and last known clean snapshot for snarOS GPT data disks."""
from pathlib import Path
import argparse,os,struct,tempfile,re,fcntl,contextlib
FIRST=2048
TOTAL=131072
DATA=FIRST+32+2048
LIMIT=TOTAL-2080+2
SIZE=(FIRST+TOTAL+33)*512
MASK=0xfffffff
def require(ok,message):
    if not ok:raise ValueError(message)
def u16(p,i):return struct.unpack_from("<H",p,i)[0]
def u32(p,i):return struct.unpack_from("<I",p,i)[0]
def cluster(e):return u16(e,20)*65536+u16(e,26)
def long_name(rows,short):
    require(len(rows)<=2,"long name exceeds supported size")
    check=0
    for b in short:check=(((check&1)<<7)+(check>>1)+b)&255
    units=[]
    for i,r in enumerate(reversed(rows),1):
        require(r[0]==i+(64 if i==len(rows) else 0) and r[13]==check and not r[12] and not u16(r,26),"bad VFAT sequence or checksum")
        units.extend(u16(r,k) for k in (1,3,5,7,9,14,16,18,20,22,24,28,30))
    if 0 in units:
        n=units.index(0);require(all(x==65535 for x in units[n+1:]),"bad VFAT padding");units=units[:n]
    require(all(x<128 for x in units),"unsupported VFAT encoding")
    name=''.join(map(chr,units))
    require(re.fullmatch(r'[A-Z0-9_-]+(?:\.[A-Z0-9_-]+)?',name),"invalid VFAT name")
    return name
def validate(b,template):
    require(len(b)==len(template)==SIZE,"unexpected disk size")
    prefix=(FIRST+32)*512
    require(b[:prefix]==template[:prefix] and b[-33*512:]==template[-33*512:],"GPT or reserved FAT geometry changed")
    fat=b[prefix:prefix+524288]
    require(fat==b[prefix+524288:prefix+1048576],"FAT mirrors disagree")
    require(u32(fat,0)&MASK==0xffffff8 and u32(fat,4)&MASK==MASK,"dirty FAT or hard error")
    def link(c):return u32(fat,c*4)&MASK
    seen=set();files=0;dirs=0
    def chain(c):
        a=[]
        while True:
            require(2<=c<LIMIT and len(a)<128,"invalid or oversized chain")
            require(c not in seen,"cross-linked or cyclic cluster "+str(c))
            seen.add(c);a.append(c);c=link(c)
            if c>=0xffffff8:return a
    def directory(c,parent,depth):
        nonlocal files,dirs
        require(depth<=8,"directory depth exceeded")
        dirs+=1;names=set();aliases=set();end=False
        for idx,num in enumerate(chain(c)):
            start=(DATA+num-2)*512;page=b[start:start+512];rows=[]
            for k in range(0,512,32):
                e=page[k:k+32]
                if depth and not idx and k<64:
                    require(e[:11]==(b'.          ' if not k else b'..         ') and e[11]==16 and cluster(e)==(c if not k else parent),"broken dot entries")
                    continue
                if not e[0]:end=True
                if end or e[0]==229:
                    require(not rows,"orphan VFAT entry")
                    if end:require(e[0] in (0,229),"live record after end marker")
                    continue
                if e[11]==15:rows.append(e);continue
                require(e[11] in (16,32,33),"unsupported entry attributes")
                short=bytes(e[:11]);require(short not in aliases,"duplicate alias");aliases.add(short)
                base=short[:8].rstrip(b' ');ext=short[8:].rstrip(b' ')
                require(re.fullmatch(rb'[A-Z0-9_-]+',base) and re.fullmatch(rb'[A-Z0-9_-]*',ext),"invalid short name")
                name=long_name(rows,short) if rows else (base+(b'.'+ext if ext else b'')).decode()
                rows=[];require(name not in names,"duplicate name");names.add(name)
                first=cluster(e);length=u32(e,28)
                if e[11]&16:
                    require(not length,"directory size");directory(first,0 if c==2 else c,depth+1)
                else:
                    files+=1
                    require(length<=65536 and (len(chain(first))==(length+511)//512 if length else first==0),"file size and chain disagree")
            require(not rows,"orphan long name")
    directory(2,0,0)
    for c in range(2,LIMIT):
        if link(c) and c not in seen:raise ValueError("orphan cluster "+str(c))
    return f"FSCK OK files={files} directories={dirs} allocated={len(seen)}"
def read_image(p):
    require(not p.is_symlink() and p.is_file() and p.stat().st_size==SIZE,"invalid disk image "+str(p))
    return p.read_bytes()
@contextlib.contextmanager
def locked(path):
    lock=path.with_suffix(".lock")
    if lock.is_symlink():raise ValueError("unsafe lock path")
    with lock.open("a+b") as f:
        fcntl.flock(f,fcntl.LOCK_EX|fcntl.LOCK_NB)
        yield
def publish(path,b,replace=False):
    require(not path.is_symlink(),"unsafe snapshot path")
    if not replace:require(not path.exists(),"destination exists")
    fd,tmp=tempfile.mkstemp(dir=path.parent,prefix=".snar-snapshot-")
    try:
        with os.fdopen(fd,'wb') as f:
            f.write(b);f.flush();os.fsync(f.fileno())
        if replace:os.replace(tmp,path)
        else:os.link(tmp,path)
        directory=os.open(path.parent,os.O_DIRECTORY)
        try:os.fsync(directory)
        except OSError:pass # some WSL mounted directories do not support directory fsync
        finally:os.close(directory)
    finally:Path(tmp).unlink(missing_ok=True)
def checkpoint(path,template):
    b=read_image(path);print(validate(b,read_image(template)),flush=True)
    publish(path.with_suffix(".previous.img"),b,True)
def recover(path,template):
    b=read_image(path.with_suffix(".previous.img"));print(validate(b,read_image(template)))
    out=path.with_suffix(".recovered.img");publish(out,b)
    print("Verified separate recovery image:",out)
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("action",choices=["check","recover"]);p.add_argument("template",type=Path)
    a=p.parse_args();disk=Path("data/snarOS-disk.img")
    try:
        require(not disk.parent.is_symlink(),"unsafe data directory")
        with locked(disk):
            if a.action=="check":print(validate(read_image(disk),read_image(a.template)))
            else:recover(disk,a.template)
    except (OSError,ValueError) as e:raise SystemExit("Storage check stopped: "+str(e))
