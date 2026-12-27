#!/usr/bin/env python3
"""OVMF smoke test. Uses non-Secure-Boot firmware and private variable-store copies."""
import argparse
import os
from pathlib import Path
import re
import shutil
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

MARKERS=("SNAROS P18 UEFI ENTRY","SNAROS P18 ELF64 LOADED","SNAROS P18 EXIT_BOOT_SERVICES OK",
         "SNAROS P18 KERNEL64 ENTRY","SNAROS P18 LONG MODE OK","SNAROS P18 STACK AND SECTIONS OK",
         "SNAROS P18 MEMORY MAP OK","SNAROS P18 GOP OK","PHASE 18 X86_64 UEFI BOOT PASS")

def boot(build,ram,test):
    code,template=firmware()
    image=(build/"snarOS-uefi.img").resolve()
    if not image.is_file():raise SystemExit("Missing UEFI disk image.")
    log=(build/f"serial-{ram}.log").resolve()
    log.unlink(missing_ok=True)
    with tempfile.TemporaryDirectory(prefix="ovmf-",dir=build) as tmp:
        var=Path(tmp)/"vars.fd";shutil.copyfile(template,var)
        cmd=[os.environ.get("QEMU64","qemu-system-x86_64"),"-machine","q35","-m",ram,
             "-no-reboot","-no-shutdown","-vga","std",
             "-drive",f"if=pflash,format=raw,readonly=on,file={code.resolve()}",
             "-drive",f"if=pflash,format=raw,file={var.resolve()}",
             "-drive",f"if=none,id=snaros,format=raw,readonly=on,file={image}",
             "-device","virtio-blk-pci,drive=snaros,bootindex=1",
             "-serial",f"file:{log}","-monitor","none"]
        if not test:
            print("Serial log:",log,flush=True)
            return subprocess.call(cmd)
        cmd+=["-display","none"]
        with (build/f"qemu-{ram}.log").open("w") as err:
            proc=subprocess.Popen(cmd,stdout=err,stderr=err)
            try:
                deadline=time.monotonic()+90
                while time.monotonic()<deadline:
                    content=log.read_text(errors="replace") if log.exists() else ""
                    if "SNAROS P18 FAIL" in content:raise RuntimeError("Loader/kernel reported failure")
                    if MARKERS[-1] in content:
                        pos=-1
                        for marker in MARKERS:
                            pos=content.find(marker,pos+1)
                            if pos<0:raise RuntimeError("Missing/out-of-order marker "+marker)
                        match=re.search(r"SNAROS P18 CONVENTIONAL PAGES 0x([0-9a-f]{16})",content)
                        if not match or int(match[1],16)==0:raise RuntimeError("No conventional memory")
                        print(f"PASS: OVMF boot {ram}; conventional pages 0x{match[1]}")
                        return int(match[1],16)
                    if proc.poll() is not None:raise RuntimeError(f"QEMU exited with {proc.returncode}")
                    time.sleep(.2)
                raise RuntimeError("QEMU timeout waiting for final marker")
            except RuntimeError as exc:
                print(log.read_text(errors="replace") if log.exists() else "(no serial output)")
                raise SystemExit(f"{exc}; logs: {log}, {build}/qemu-{ram}.log")
            finally:
                proc.terminate()
                try:proc.wait(timeout=5)
                except subprocess.TimeoutExpired:proc.kill();proc.wait()

def main():
    p=argparse.ArgumentParser()
    mode=p.add_mutually_exclusive_group(required=True)
    mode.add_argument("--test",action="store_true");mode.add_argument("--run",action="store_true")
    p.add_argument("build",type=Path);p.add_argument("--ram",default="256M");a=p.parse_args()
    if a.test:
        low=boot(a.build,"128M",True);high=boot(a.build,"512M",True)
        if high<=low:raise SystemExit("Memory-map growth check failed")
        print("PHASE 18 UEFI REGRESSION PASS")
    else:raise SystemExit(boot(a.build,a.ram,False))
if __name__=="__main__":main()
