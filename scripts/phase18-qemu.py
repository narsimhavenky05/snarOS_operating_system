#!/usr/bin/env python3
"""OVMF smoke test. Uses non-Secure-Boot firmware and private variable-store copies."""
import argparse
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
sys.dont_write_bytecode=True
import phase46_disk as safety
from phase63_70 import CHECKS, proof
from phase110_cases import CASES
from phase130_cases import cases130
import os
from pathlib import Path
import re
import shutil
import socket
import json
import subprocess
import tempfile
import time

def firmware():
    code=os.environ.get("OVMF_CODE")
    var=os.environ.get("OVMF_VARS")
    if code or var:
        if not code or not var:raise SystemExit("Set both OVMF_CODE and OVMF_VARS.")
        pair=Path(code),Path(var)
        if all(p.is_file() for p in pair):return pair
        raise SystemExit("OVMF override path missing.")
    for directory in (Path("/usr/share/OVMF"),Path("/usr/share/edk2/ovmf")):
        for suffix in ("_4M",""):
            pair=directory/f"OVMF_CODE{suffix}.fd",directory/f"OVMF_VARS{suffix}.fd"
            if all(p.is_file() for p in pair):return pair
    raise SystemExit("Non-Secure-Boot OVMF CODE/VARS pair not found. Install ovmf or set both paths.")

PREAMBLE=("SNAROS P18 UEFI ENTRY","SNAROS P18 ELF64 LOADED","SNAROS P18 EXIT_BOOT_SERVICES OK",
          "SNAROS P18 KERNEL64 ENTRY","SNAROS P18 LONG MODE OK","SNAROS P18 STACK AND SECTIONS OK",
          "SNAROS P18 MEMORY MAP OK","SNAROS P19 CPU FEATURES OK","SNAROS P19 GDT TSS OK",
          "SNAROS P19 IDT OK","SNAROS P19 BREAKPOINT OK","SNAROS P19 IST OK")
SUCCESS_MARKERS=("PHASE 19 CPU FOUNDATION PASS","PHASE 20 PHYSICAL MEMORY PASS","PHASE 21 VIRTUAL MEMORY PASS","PHASE 22 HEAP PASS","PHASE 23 LOCAL APIC PASS","PHASE 18 X86_64 UEFI BOOT PASS")
MARKERS=PREAMBLE+("SNAROS P20 PMM MAP OK","SNAROS P20 PMM LIMIT BYTES ",
    "SNAROS P20 PMM MANAGED FRAMES ","SNAROS P20 PMM FREE FRAMES ",
    "SNAROS P20 PMM ALLOCATED FRAMES ","SNAROS P20 PMM STRESS OK",
    "SNAROS P21 NX PAT FEATURES OK","SNAROS P21 KERNEL PERMISSIONS OK",
    "SNAROS P21 BOOT RANGES OK","SNAROS P21 DIRECT MAP OK",
    "SNAROS P21 ROOT ", "SNAROS P21 TABLE PAGES ", "SNAROS P21 TABLES READY",
    "SNAROS P21 CR3 NX WP OK", "SNAROS P21 ALIAS TLB OK", "SNAROS P21 NOT PRESENT FAULT OK",
    "SNAROS P21 WRITE PROTECT FAULT OK", "SNAROS P21 NX FAULT OK",
    "SNAROS P21 FRAME AND TABLE RECLAIM OK",
     "SNAROS P22 BACKING ROLLBACK OK","SNAROS P22 GROW AND REALLOC OK","SNAROS P22 HEAP BYTES ","SNAROS P22 HEAP FRAMES ",
    "SNAROS P22 STRESS AND OWNERSHIP OK","SNAROS P23 LEGACY PIC MASKED",
    "SNAROS P23 APIC MODE ","SNAROS P23 APIC ID ","SNAROS P23 APIC VERSION ",
    "SNAROS P23 LOCAL APIC CONFIG OK","SNAROS P23 SPURIOUS NO EOI OK",
    "SNAROS P23 SELF IPI COUNT ","SNAROS P23 REAL IRQ EOI OK",
    "SNAROS P24 ACPI MADT IOAPIC OK","SNAROS P25 HPET CALIBRATION OK",
    "SNAROS P24 ISA IRQ1 ROUTE OK","SNAROS P29 PS2 IRQ QUEUE READY",
    "SNAROS P25 TIMER IRQ OK","SNAROS P25 TICKS ","SNAROS P26 GUARDED TASKS OK","SNAROS P27 PREEMPTION OK","SNAROS P27 SWITCHES ","SNAROS P28 SYNC OK","SNAROS P28 BLOCKS ",
    "SNAROS P31 RING3 OK","SNAROS P32 ADDRESS ISOLATION OK","SNAROS P33 SYSCALLS OK","SNAROS P34 ELF64 LOAD OK","SNAROS P35 PROCESS REAP OK",
    "SNAROS P36 PCI DISCOVERY OK","SNAROS P37 BLOCK DEVICE OK","SNAROS P38 VIRTIO READ OK",
    "SNAROS P39 VFS DIRECTORY OK","SNAROS P40 FAT32 CHAIN OK","SNAROS P61 FAT32 RANGE READ OK","SNAROS P62 BUFFERED STREAM OK","SNAROS P40 DISK ELF EXEC OK",
    "SNAROS P41 PARTITION OK","SNAROS P42 WRITABLE BLOCK READY","SNAROS P43 FAT32 MUTATION READY",
    "SNAROS P18 GOP OK")+SUCCESS_MARKERS+("SNAROS P30 SHELL READY",)
FAULTS={1:(6,0),2:(0,0),3:(13,0x38)}

def ordered(content,markers):
    pos=-1
    for marker in markers:
        pos=content.find(marker,pos+1)
        if pos<0:raise RuntimeError("Missing/out-of-order marker "+marker)

def check_fault(content,variant):
    if variant==4:
        vector,error=14,0
        prefix=MARKERS[:MARKERS.index("SNAROS P22 BACKING ROLLBACK OK")]+("SNAROS P21 FATAL PAGE FAULT",)
    else:
        vector,error=FAULTS[variant]
        prefix=PREAMBLE+(f"SNAROS P19 FATAL TEST=0x{variant:016x}",)
    ordered(content,prefix+("SNAROS P19 PANIC",
        f"VECTOR=0x{vector:016x}",f"ERROR=0x{error:016x}","RIP=0x","RSP=0x","CS=0x","SS=0x",
        "RFLAGS=0x","FRAME=0x","RAX=0x","R15=0x","SNAROS P19 HALTED"))
    if variant==4:
        ordered(content,("SNAROS P19 PANIC","CR2=0xffff900000100000","SNAROS P19 HALTED"))
    if any(marker in content for marker in SUCCESS_MARKERS):
        raise RuntimeError("Fatal test incorrectly reached success")
    for name in ("RIP","RSP","FRAME"):
        match=re.search(rf"(?m)^{name}=0x([0-9a-f]{{16}})$",content)
        if not match or not int(match[1],16):raise RuntimeError("Invalid panic "+name)
    print(f"PASS: expected fault test {variant}, vector {vector}, expected error code {error:#x}, diagnostic halt")

def check_normal(content):
    ordered(content,MARKERS)
    if "SNAROS P19 PANIC" in content or "SNAROS P18 FAIL" in content or "SNAROS P19 FAIL" in content:
        raise RuntimeError("Unexpected panic or failure in success log")
    def hexfield(name):
        values=re.findall(r"(?m)^"+re.escape(name)+r"0x([0-9a-f]{16})$",content)
        if len(values)!=1:raise RuntimeError("Missing or duplicate statistic: "+name)
        return int(values[0],16)
    conventional=hexfield("SNAROS P18 CONVENTIONAL PAGES ")
    cap=hexfield("SNAROS P20 PMM LIMIT BYTES ")
    managed=hexfield("SNAROS P20 PMM MANAGED FRAMES ")
    free=hexfield("SNAROS P20 PMM FREE FRAMES ")
    allocated=hexfield("SNAROS P20 PMM ALLOCATED FRAMES ")
    if not (0<cap<=64*1024**3 and cap%4096==0 and
            256<=managed<=min(conventional,cap//4096) and
            free==managed and allocated==0):
        raise RuntimeError("Invalid or leaked PMM statistics")
    root=hexfield("SNAROS P21 ROOT ")
    tables=hexfield("SNAROS P21 TABLE PAGES ")
    if not (root and root%4096==0 and 4<=tables<=512):
        raise RuntimeError("Invalid page-table root or pool usage")
    heap=hexfield("SNAROS P22 HEAP BYTES ")
    frames=hexfield("SNAROS P22 HEAP FRAMES ")
    mode=hexfield("SNAROS P23 APIC MODE ")
    apic_id=hexfield("SNAROS P23 APIC ID ")
    version=hexfield("SNAROS P23 APIC VERSION ")
    count=hexfield("SNAROS P23 SELF IPI COUNT ")
    if not (16384<heap<=16*1024**2 and heap%4096==0 and frames==heap//4096 and frames<=free):
        raise RuntimeError("Invalid heap backing accounting")
    if not (mode in (1,2) and apic_id<=(255 if mode==1 else 0xffffffff) and
            0x10<=(version&255)<255 and 3<=((version>>16)&255)<=6 and count==2):
        raise RuntimeError("Invalid APIC mode, version or real IRQ count")
    if hexfield("SNAROS P25 TICKS ")<3 or hexfield("SNAROS P27 SWITCHES ")<2 or hexfield("SNAROS P28 BLOCKS ")<2:
        raise RuntimeError("Timer/scheduler/synchronization did not make progress")
    return conventional,managed
def check_growth(low,high):
    if high[0]<=low[0] or high[1]<=low[1]:
        raise RuntimeError("Memory-map/PMM growth check failed")


def shell_smoke(sockpath,log,proc,persisted=False):
    # One key at a time: QEMU injects actual PS/2 make/release events.
    def wait_for(markers,start):
        deadline=time.monotonic()+(180 if any("Signed in" in m or "Storage synced." in m or "User created" in m for m in markers) else 15)
        while time.monotonic()<deadline:
            content=log.read_text(errors="replace")
            if "SNAROS P19 PANIC" in content or "SNAROS P18 FAIL" in content or proc.poll() is not None:
                raise RuntimeError("Guest failed during shell test")
            if all(m in content[start:] for m in markers):return
            time.sleep(.1)
        raise RuntimeError("Shell did not process real keyboard input: "+str(markers))
    with socket.socket(socket.AF_UNIX,socket.SOCK_STREAM) as sock:
        sock.settimeout(10);sock.connect(str(sockpath))
        with sock.makefile("rwb") as stream:
            def receive():
                data=stream.readline()
                if not data:raise RuntimeError("QMP disconnected")
                return json.loads(data)
            if "QMP" not in receive():raise RuntimeError("Missing QMP greeting")
            def command(name,args=None):
                msg={"execute":name}
                if args is not None:msg["arguments"]=args
                stream.write((json.dumps(msg)+"\n").encode());stream.flush()
                while True:
                    response=receive()
                    if "error" in response:raise RuntimeError("QMP: "+str(response))
                    if "return" in response:return response["return"]
            command("qmp_capabilities")
            cases=[
                (["h","e","l","p","ret"],["SNAROS P30 CMD help","Commands: help mem time ps echo clear version run disk ls cat wc crc32 stat"]),
                (["e","c","h","o","spc","o","x","backspace","k","ret"],["SNAROS P30 CMD echo","\nok\n"]),
                (["m","e","m","ret"],["SNAROS P30 CMD mem","Free frames: "]),
                (["t","i","m","e","ret"],["SNAROS P30 CMD time","Timer ticks: "]),
                (["p","s","ret"],["SNAROS P30 CMD ps","ID STATE RUNS"]),
                (["r","u","n","spc","h","e","l","l","o","ret"],["SNAROS P30 CMD run","Hello from Ring 3 snarOS!","Process exit: 42"]),
                (["d","i","s","k","ret"],["SNAROS P30 CMD disk","FAT32 mounted at /"]),
                (["l","s","ret"],["SNAROS P30 CMD ls","README.TXT","DOCS/","BIN/"]),
                (["c","a","t","spc","slash","r","e","a","d","m","e","dot","t","x","t","ret"],["SNAROS P30 CMD cat","snarOS storage online."]),
                (["r","u","n","spc","slash","b","i","n","slash","h","e","l","l","o","dot","e","l","f","ret"],["SNAROS P30 CMD run","Hello from Ring 3 snarOS!","Process exit: 42"])]
            def keys(command):
                mapping={"|":"shift-backslash","&":"shift-7","<":"shift-comma","$":"shift-4"," ":"spc","/":"slash",".":"dot","-":"minus"}
                return [mapping.get(c,c) for c in command]+["ret"]
            def test_cmd(line,*expected):
                cases.append((keys(line),["SNAROS P30 CMD "+line.split()[0]+"\n",*expected]))
            test_cmd("tree /docs","CHAIN.TXT","EMPTY.TXT")
            test_cmd("echo recall","\nrecall\n")
            cases.append((["up","ret"],["SNAROS P30 CMD echo","\nrecall\n"]))
            test_cmd("history","echo recall")
            test_cmd("version","snarOS x86-64 UEFI - phase 130")
            cases.append((keys("echo assert 1 eq 2 ")[:-1]+["shift-dot"]+keys(" /fail80.sh"),["snarOS> "]))
            for _, checks in CHECKS.values():
                for line, output in checks:
                    test_cmd(line, proof(line, output))
            test_cmd("rm /fail80.sh","Saved.")
            test_cmd("wc /readme.txt","Lines: 1 Words: 3 Bytes: 23")
            test_cmd("crc32 /readme.txt","CRC32: 6e31ae18")
            cases.append((["e","c","o","left","h","end","spc","x","ret"],["SNAROS P30 CMD echo","\nx\n"]))
            cases.append((["c","a","t","spc","slash","r","e","a","tab","ret"],["snarOS storage online."]))
            cases.append((["e","c","h","o","spc","a","semicolon","p","w","d","ret"],["\na\n","SNAROS P30 CMD pwd"]))
            if not persisted:
                cases.append((keys("echo echo done ")[:-1]+["shift-dot"]+keys(" /check.sh"),["snarOS> "]))
                cases.append((keys("source /check.sh"),["SNAROS P30 CMD echo","\ndone\n"]))
                test_cmd("rm /check.sh","Saved.")
                test_cmd("mkdir /work","\nSaved.\n")
                test_cmd("cd /work","\n/WORK\n")
                test_cmd("pwd","\n/WORK\n")
                test_cmd("write note.txt alpha","\nSaved.\n")
                test_cmd("append note.txt beta","\nSaved.\n")
                test_cmd("cat note.txt","\nalphabeta\n")
                test_cmd("cp note.txt project-notes-2026.txt","Copied.")
                test_cmd("mv project-notes-2026.txt release-notes.txt","Moved.")
                test_cmd("cat release-notes.txt","\nalphabeta\n")
                test_cmd("stat project-notes-2026.txt","Path not found.")
                test_cmd("touch temp.txt","\nSaved.\n")
                test_cmd("rm temp.txt","\nSaved.\n")
                test_cmd("stat temp.txt","\nPath not found.\n")
                test_cmd("mkdir temp","\nSaved.\n")
                test_cmd("rmdir temp","\nSaved.\n")
                test_cmd("cd ..","\n/\n")
                test_cmd("run /bin/fstest.elf","Filesystem syscalls OK\n","Process exit: 43")
                test_cmd("stat /discard.txt","\nPath not found.\n")
            else:
                test_cmd("cat /work/release-notes.txt","\nalphabeta\n")
                test_cmd("cat /work/note.txt","\nalphabeta\n")
                test_cmd("cat /fdtest.txt","\nfd persistence proof\n")
                test_cmd("stat /work/temp.txt","\nPath not found.\n")
                test_cmd("stat /work/temp","\nPath not found.\n")
                test_cmd("stat /discard.txt","\nPath not found.\n")
            for _, cmd, marker in CASES:
                cases.append((keys(cmd) if isinstance(cmd,str) else cmd,[marker]))
            # Only the disposable test image gets these synthetic credentials.
            rootpw,peerpw="testroot128x","testuser128x"
            wait_for(["login: " if persisted else "New password: "],0)
            first=[(keys("root"),["Password: "])] if persisted else [(keys(rootpw),["Confirm password: "])]
            cases=first+[(keys(rootpw),["Signed in as root","snarOS> "])]+cases
            cases.extend([(keys("whoami"),["\nroot\n"]),(keys("id"),["uid=0 gid=0"])])
            if not persisted:
                cases.extend([(keys("useradd alice"),["New password: "]),
                              (keys(peerpw),["Confirm password: "]),
                              (keys(peerpw),["User created."])])
            cases.extend([(keys("logout"),["login: "]),(keys("alice"),["Password: "]),
                          (keys(peerpw),["Signed in as alice","snarOS> "]),
                          (keys("id"),["uid=1000 gid=100"]),
                          (keys("groups"),["\nusers\n"]),
                          (keys("pwd"),["/HOME/ALICE"]),
                          (keys("exec env"),["USER=alice","HOME=/HOME/ALICE"]),
                          (keys("useradd bob"),["Permission denied."]),
                          (keys("exec cat /auth.dat"),["Cannot open file."]),
                          (keys("kernel"),["login: "])])
            if not persisted:
                cases.extend((keys(cmd),[marker]) for _,cmd,marker in cases130(rootpw,peerpw))
            for sequence,expected in cases:
                start=len(log.read_text(errors="replace"))
                for key in sequence:
                    command("human-monitor-command",{"command-line":"sendkey "+key+" 35"})
                    time.sleep(.10)
                wait_for(expected,start)
                if any(secret in log.read_text(errors="replace")[start:] for secret in (rootpw,peerpw)):
                    raise RuntimeError("Password was echoed to serial")
                if expected == ["Input received.\n"] and "quiet" in log.read_text(errors="replace")[start:]:
                    raise RuntimeError("Hidden input echoed")
    print("PASS: real QMP input, FAT32 mutations and Ring 3 descriptors" if not persisted else "PASS: fresh OVMF boot reads persisted files and deletion state")

def interactive(cmd, log, disk, template):
    cmd = [*cmd, "-device", "isa-debug-exit,iobase=0xf4,iosize=0x04"]
    cmd.remove("-no-shutdown")
    while True:
        safety.checkpoint(disk, template)
        log.unlink(missing_ok=True)
        result = subprocess.call(cmd)
        lines = log.read_text(errors="replace").splitlines() if log.exists() else []
        if result == 35 and "SNAROS P51 REBOOT" in lines:
            continue
        if result == 33 and "SNAROS P51 SHUTDOWN" in lines:
            return 0
        return result

def persistent_disk(template):
    # Only a dedicated regular disk-image file. Never open a physical host disk.
    directory=Path("data")
    if directory.is_symlink():raise SystemExit("Refusing symlink data directory")
    directory.mkdir(exist_ok=True)
    path=directory/"snarOS-disk.img"
    if path.is_symlink():raise SystemExit("Refusing symlink data disk")
    if not path.exists():
        with template.open("rb") as src,path.open("xb") as dst:
            shutil.copyfileobj(src,dst,1024*1024)
            dst.flush();os.fsync(dst.fileno())
    if not path.is_file() or path.stat().st_size!=template.stat().st_size:raise SystemExit("Unexpected persistent disk size/type; preserve or back it up before replacing.")
    with path.open("rb") as f:
        f.seek(512+56)
        if f.read(16)!=bytes.fromhex("1142c48fab6cf346b1050f30d9200100"):raise SystemExit("Not a snarOS dedicated data image.")
    print("Persistent data disk:",path.resolve(),flush=True)
    resolved=path.resolve()
    if "," in str(resolved):raise SystemExit("Comma in disk path not supported")
    return resolved

def boot(build,ram,test,fault=0,data_override=None,persisted=False):
    code,template=firmware()
    image=(build/"snarOS-uefi.img").resolve()
    if not image.is_file():raise SystemExit("Missing UEFI disk image.")
    log=(build/f"serial-{ram}.log").resolve()
    qlog=(build/f"qemu-{ram}.log").resolve()
    log.unlink(missing_ok=True);qlog.unlink(missing_ok=True)
    # Keep emulator I/O off Windows-mounted paths. Retain logs in BUILD even on failure.
    with tempfile.TemporaryDirectory(prefix="snaros64-") as tmp:
        tmp=Path(tmp)
        var=tmp/"vars.fd";shutil.copyfile(template,var)
        disk=tmp/"snarOS-uefi.img";shutil.copyfile(image,disk)
        temporary_log=tmp/"serial.log"
        cmd=[os.environ.get("QEMU64","qemu-system-x86_64"),"-machine","q35","-m",ram,
             "-no-reboot","-no-shutdown","-vga","std",
             "-drive",f"if=pflash,format=raw,readonly=on,file={code.resolve()}",
             "-drive",f"if=pflash,format=raw,file={var}",
             "-drive",f"if=none,id=snaros,format=raw,readonly=on,file={disk}",
             "-device","virtio-blk-pci,disable-legacy=off,drive=snaros,bootindex=1",
             "-serial",f"file:{temporary_log}","-monitor","none"]
        if not fault:
            data=(build/"snarOS-data.img").resolve()
            if not data.is_file():raise SystemExit("Missing FAT32 data image.")
            data_copy=data_override if test else persistent_disk(data)
            if data_copy is None:raise RuntimeError("Regression requires an isolated writable copy")
            cmd+=["-drive",f"if=none,id=snardata,format=raw,cache=writeback,file={data_copy}",
                  "-device","virtio-blk-pci,disable-legacy=on,drive=snardata"]
        if not test:
            print("Serial log (copied on exit):",log,flush=True)
            try:
                with safety.locked(data_copy):
                    return interactive(cmd,temporary_log,data_copy,data)
            except (ValueError,OSError) as e:
                raise SystemExit("Disk preflight stopped. Preserve data and run make disk-check. "+str(e))
            finally:
                if temporary_log.exists():shutil.copyfile(temporary_log,log)
        cmd+=["-display","none"]
        qmp=tmp/"qmp.sock"
        if not fault:cmd+=["-qmp",f"unix:{qmp},server=on,wait=off"]
        temporary_qlog=tmp/"qemu.log"
        with temporary_qlog.open("w") as err:
            proc=None
            try:
                proc=subprocess.Popen(cmd,stdout=err,stderr=err)
                deadline=time.monotonic()+90
                while time.monotonic()<deadline:
                    content=temporary_log.read_text(errors="replace") if temporary_log.exists() else ""
                    if "SNAROS P18 FAIL" in content or "SNAROS P19 FAIL" in content:
                        raise RuntimeError("Loader/kernel reported failure")
                    if not fault and "SNAROS P19 PANIC" in content:
                        raise RuntimeError("Unexpected CPU panic during normal boot")
                    if fault and "SNAROS P19 HALTED" in content:
                        time.sleep(.2)
                        content=temporary_log.read_text(errors="replace")
                        if proc.poll() is not None:raise RuntimeError("QEMU exited during fatal test")
                        check_fault(content,fault)
                        return 0
                    if MARKERS[-1] in content:
                        if fault:raise RuntimeError("Expected fatal exception, got normal boot")
                        conventional,managed=check_normal(content)
                        if content.count("Welcome to snarOS\n\nType 'help' for available commands.\n\n") != 1:
                            raise RuntimeError("Unexpected Phase 51 greeting")
                        shell_smoke(qmp,temporary_log,proc,persisted)
                        print(f"PASS: OVMF boot {ram}; conventional frames {conventional}, managed frames {managed}")
                        return conventional,managed
                    if proc.poll() is not None:raise RuntimeError(f"QEMU exited with {proc.returncode}")
                    time.sleep(.2)
                raise RuntimeError("QEMU timeout waiting for final marker")
            except (RuntimeError,OSError,ValueError) as exc:
                print(temporary_log.read_text(errors="replace") if temporary_log.exists() else "(no serial output)")
                raise SystemExit(f"{exc}; logs: {log}, {qlog}")
            finally:
                if proc is not None and proc.poll() is None:
                    proc.terminate()
                    try:proc.wait(timeout=5)
                    except subprocess.TimeoutExpired:proc.kill();proc.wait()
                for src,dest in ((temporary_log,log),(temporary_qlog,qlog)):
                    if src.exists():shutil.copyfile(src,dest)

def main():
    p=argparse.ArgumentParser()
    mode=p.add_mutually_exclusive_group(required=True)
    mode.add_argument("--test",action="store_true");mode.add_argument("--run",action="store_true")
    p.add_argument("build",type=Path);p.add_argument("--ram",default="256M")
    p.add_argument("--fault",type=int,choices=(1,2,3,4),default=0)
    a=p.parse_args()
    if a.fault and not a.test:p.error("--fault requires --test")
    if a.fault:
        boot(a.build,"128M",True,a.fault)
    elif a.test:
        with tempfile.TemporaryDirectory(prefix="snaros-persist-") as tmp:
            data=Path(tmp)/"snarOS-data.img"
            shutil.copyfile(a.build/"snarOS-data.img",data)
            low=boot(a.build,"128M",True,data_override=data)
            print(safety.validate(safety.read_image(data),safety.read_image(a.build/"snarOS-data.img")))
            boot(a.build,"256M",True,data_override=data,persisted=True)
            high=boot(a.build,"512M",True,data_override=data,persisted=True)
        check_growth(low,high)
        print("PHASE 18 UEFI REGRESSION PASS")
        print("PHASE 19 NORMAL CPU BOOT PASS")
        print("PHASE 20 PMM QEMU BOOT PASS")
        print("PHASE 21 VMM QEMU BOOT PASS")
        print("PHASE 22 HEAP QEMU BOOT PASS")
        print("PHASE 23 LOCAL APIC QEMU BOOT PASS")
    else:raise SystemExit(boot(a.build,a.ram,False))
if __name__=="__main__":main()
