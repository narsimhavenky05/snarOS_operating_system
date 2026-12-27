import runpy, contextlib, io
from pathlib import Path
old=runpy.run_path(str(Path(__file__).resolve().parents[1]/"phase20/test_runner.py"))
checker=old["checker"]
good=old["make_log"]()
for label in ("SNAROS P21 CR3 NX WP OK","SNAROS P21 ALIAS TLB OK","SNAROS P21 NOT PRESENT FAULT OK",
              "SNAROS P21 WRITE PROTECT FAULT OK","SNAROS P21 NX FAULT OK","SNAROS P21 FRAME AND TABLE RECLAIM OK"):
    old["rejects"](good.replace(label,""))
old["rejects"](good.replace("SNAROS P21 ROOT 0x0000000001000000","SNAROS P21 ROOT 0x0000000001000001"))
old["rejects"](good.replace("SNAROS P21 TABLE PAGES 0x0000000000000010","SNAROS P21 TABLE PAGES 0x0000000000000201"))
fault=good.split("SNAROS P22 BACKING ROLLBACK OK")[0]+"SNAROS P21 FATAL PAGE FAULT\nSNAROS P19 PANIC\nVECTOR=0x000000000000000e\nERROR=0x0000000000000000\n"
fault+="".join(f"{name}=0x0000000000001000\n" for name in ("RIP","RSP","CS","SS","RFLAGS","FRAME","RAX","R15"))
fault+="CR2=0xffff900000100000\nSNAROS P19 HALTED\n"
with contextlib.redirect_stdout(io.StringIO()):
    checker["check_fault"](fault,4)
for bad in (fault.replace("CR2=0xffff900000100000","CR2=0x0000000000001000"),
            fault.replace("VECTOR=0x000000000000000e","VECTOR=0x000000000000000d"),
            fault+"PHASE 21 VIRTUAL MEMORY PASS\n"):
    try:checker["check_fault"](bad,4)
    except RuntimeError:pass
    else:raise AssertionError("bad page-fault log accepted")
print("PASS: VMM log checker rejects absent protection tests and incorrect fatal page-fault address/code")
