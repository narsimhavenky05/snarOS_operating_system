#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=build/phase16-report
mkdir -p "$out"
exec > >(tee "$out/regression.log") 2>&1
trap 'printf "\nPHASE 16 REGRESSION FAILED (line %s)\n" "$LINENO" >&2' ERR
export LC_ALL=C
# Distinct fresh variant directories prevent stale EXCEPTION_TEST reuse.
# Override the tool names only for the separately reported CI compiler lane.
build_flags=(ARCH=i686 AS="${NASM:-nasm}" GAS="${CROSS_AS:-i686-elf-as}" CC="${CROSS_CC:-i686-elf-gcc}" LD="${CROSS_LD:-i686-elf-ld}" OBJCOPY="${CROSS_OBJCOPY:-i686-elf-objcopy}" STRICT=1)
git rev-parse HEAD > "$out/source-commit.txt"
git status --short > "$out/source-status.txt"
python3 scripts/phase16-source-audit.py > "$out/source-audit.json"
"${CROSS_CC:-i686-elf-gcc}" --version > "$out/compiler.txt"
"${QEMU:-qemu-system-i386}" --version > "$out/qemu-version.txt"
python3 scripts/phase17-arch-check.py | tee "$out/architecture-check.log"
bash scripts/phase16-host-tests.sh | tee "$out/host-tests.log"
for case in 0 1 2 3 4 5 6; do
    dir="$out/variant-$case"
    make "${build_flags[@]}" BUILD="$dir" EXCEPTION_TEST="$case" rebuild
    python3 scripts/phase16-audit.py "$dir" > "$out/layout-$case.json"
done
rep="$out/repro"
make "${build_flags[@]}" BUILD="$rep" EXCEPTION_TEST=0 rebuild
for file in boot.bin stage2.bin kernel.bin kernel.elf snarOS.img; do
    cmp "$rep/$file" "$out/variant-0/$file"
done
echo "REPRODUCIBLE BUILD PASS (same toolchain)"
for ram in 64M 128M 512M; do
    python3 scripts/phase16-qemu.py "$out/variant-0/snarOS.img" "$out/boot-$ram.serial.log" --ram "$ram" | tee "$out/boot-$ram.json"
done
for case in 1 2 3 4 5 6; do
    python3 scripts/phase16-qemu.py "$out/variant-$case/snarOS.img" "$out/fault-$case.serial.log" --case "$case" | tee "$out/fault-$case.json"
done
echo "PHASE 16 REGRESSION PASS"
