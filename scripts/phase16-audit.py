#!/usr/bin/env python3
"""Fail closed on malformed Phase 15/16 BIOS disk or ELF layout."""
import hashlib
import json
import struct
import sys
from pathlib import Path


def require(condition, message):
    if not condition:
        raise ValueError(message)


def audit(build):
    files = {name: (build / name).read_bytes()
             for name in ("boot.bin", "stage2.bin", "kernel.bin",
                          "kernel.elf", "snarOS.img")}
    boot, stage, kernel, elf, image = files.values()
    require(len(boot) == 512 and boot[-2:] == b"\x55\xaa", "boot sector/signature")
    require(len(stage) == 2048, "stage 2 size")
    require(0 < len(kernel) <= 896 * 512, "kernel load window")
    expected = boot + stage + kernel + bytes((-len(kernel)) % 512)
    require(image == expected, "disk layout or zero padding mismatch")
    require(len(elf) >= 52 and elf[:7] == b"\x7fELF\x01\x01\x01", "ELF32 little-endian")
    (etype, machine, version, entry, phoff, shoff, flags, ehsize,
     phentsize, phnum, shentsize, shnum, shstr) = struct.unpack_from("<HHIIIIIHHHHHH", elf, 16)
    require((etype, machine, version, entry, ehsize, phentsize) ==
            (2, 3, 1, 0x10000, 52, 32), "ELF executable / i386 / entry")
    require(0 < phnum and phoff >= ehsize and phoff + phnum * 32 <= len(elf),
            "invalid program headers")
    loads, stacks = [], []
    for i in range(phnum):
        typ, off, va, pa, fs, ms, fl, align = struct.unpack_from("<IIIIIIII", elf, phoff + 32*i)
        require(typ not in (2, 3), "dynamic or interpreter segment")
        if typ == 0x6474e551:
            stacks.append(fl)
        if typ != 1:
            continue
        require(fl in (4, 5, 6), "unexpected permissions / writable executable segment")
        require(va == pa and 0x10000 <= va <= va + ms <= 0x80000,
                "LOAD outside reserved memory")
        require(fs <= ms and off + fs <= len(elf), "invalid LOAD size")
        require(align > 0 and not (align & (align - 1)) and (va - off) % align == 0,
                "invalid LOAD alignment")
        if fs:
            require(kernel[va - 0x10000:va - 0x10000 + fs] == elf[off:off + fs],
                    "ELF file LOAD differs from flat kernel")
        loads.append((va, va + ms, fl))
    require(stacks == [6], "GNU_STACK must be RW, non-executable metadata")
    require(any(lo <= entry < hi and fl == 5 for lo, hi, fl in loads), "entry not RX")
    require(any(fl == 6 for lo, hi, fl in loads), "RW data missing")
    ordered = sorted(loads)
    for left, right in zip(ordered, ordered[1:]):
        require(left[1] <= right[0], "overlapping LOAD regions")
        if left[2] != right[2]:
            require((left[1] + 4095) // 4096 <= right[0] // 4096,
                    "different permissions share a page")
    return {"status": "PASS", "architecture": "ELF32 i386", "entry": hex(entry),
            "kernel_sectors": (len(kernel) + 511) // 512,
            "image_sectors": len(image) // 512,
            "kernel_memory_end": hex(max(hi for lo, hi, fl in loads)),
            "files": {name: {"bytes": len(blob), "sha256": hashlib.sha256(blob).hexdigest()}
                      for name, blob in files.items()}}


if __name__ == "__main__":
    try:
        report = audit(Path(sys.argv[1]))
        print(json.dumps(report, indent=2))
    except (OSError, ValueError, struct.error, IndexError) as exc:
        print(f"AUDIT FAIL: {exc}", file=sys.stderr)
        sys.exit(1)
