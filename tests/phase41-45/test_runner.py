import runpy,tempfile,os
from pathlib import Path
h=runpy.run_path(str(Path(__file__).resolve().parents[1]/"phase20/test_runner.py"))
good=h["make_log"]()
for marker in ("SNAROS P41 PARTITION OK","SNAROS P42 WRITABLE BLOCK READY","SNAROS P43 FAT32 MUTATION READY"):
    assert marker in good
    h["rejects"](good.replace(marker,""))
m=runpy.run_path(str(Path(__file__).resolve().parents[2]/"scripts/phase18-qemu.py"))
with tempfile.TemporaryDirectory() as d:
    old=Path.cwd()
    try:
        os.chdir(d)
        template=Path("template.img")
        data=bytearray(4096);data[568:584]=bytes.fromhex("1142c48fab6cf346b1050f30d9200100")
        template.write_bytes(data)
        p=m["persistent_disk"](template);assert p.read_bytes()==data
        data[1024]=99;p.write_bytes(data)
        assert m["persistent_disk"](template).read_bytes()==data
        p.unlink();p.symlink_to(template.resolve())
        try:m["persistent_disk"](template)
        except SystemExit:pass
        else:raise AssertionError("symlink permitted")
    finally:os.chdir(old)
print("PASS: missing storage marker rejection, persistent image not overwritten, symlink rejection")
