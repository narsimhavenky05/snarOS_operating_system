#!/usr/bin/env bash
set -euo pipefail
efi=$1
output=$2
for cmd in mkfs.fat mmd mcopy sgdisk fsck.fat; do
    command -v "$cmd" >/dev/null || { echo "Missing $cmd; install dosfstools mtools gdisk." >&2; exit 1; }
done
tmp=$(mktemp -d "$(dirname "$output")/.esp-build.XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
truncate -s 64M "$tmp/esp.fat"
mkfs.fat -F 32 -n SNAROS "$tmp/esp.fat"
mmd -i "$tmp/esp.fat" ::/EFI ::/EFI/BOOT
mcopy -i "$tmp/esp.fat" "$efi" ::/EFI/BOOT/BOOTX64.EFI
mcopy -i "$tmp/esp.fat" ::/EFI/BOOT/BOOTX64.EFI "$tmp/roundtrip.efi"
cmp "$efi" "$tmp/roundtrip.efi"
fsck.fat -n "$tmp/esp.fat"
truncate -s 80M "$tmp/disk.img"
sgdisk -o -n 1:2048:+64M -t 1:ef00 -c 1:SNAROS-ESP "$tmp/disk.img"
dd if="$tmp/esp.fat" of="$tmp/disk.img" bs=1M seek=1 conv=notrunc status=progress
sgdisk -v "$tmp/disk.img"
# Confirm exact partition contents after construction.
dd if="$tmp/disk.img" of="$tmp/extracted.fat" bs=1M skip=1 count=64 iflag=fullblock status=progress
cmp "$tmp/esp.fat" "$tmp/extracted.fat"
mv "$tmp/disk.img" "$output"
echo "PHASE 18 GPT/FAT32 IMAGE PASS"
