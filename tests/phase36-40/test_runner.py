from pathlib import Path
import runpy
h=runpy.run_path(str(Path(__file__).resolve().parents[1]/"phase20/test_runner.py"))
good=h["make_log"]()
markers=("SNAROS P36 PCI DISCOVERY OK","SNAROS P37 BLOCK DEVICE OK","SNAROS P38 VIRTIO READ OK",
         "SNAROS P39 VFS DIRECTORY OK","SNAROS P40 FAT32 CHAIN OK","SNAROS P61 FAT32 RANGE READ OK","SNAROS P62 BUFFERED STREAM OK","SNAROS P40 DISK ELF EXEC OK")
for marker in markers:
    assert marker in good
    h["rejects"](good.replace(marker,""))
h["rejects"](good.replace(markers[-1],markers[0]))
print("PASS: boot log fails when PCI, block, VirtIO, VFS, FAT32 or disk ELF evidence is missing")
