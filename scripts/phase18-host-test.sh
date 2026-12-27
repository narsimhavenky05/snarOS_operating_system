#!/usr/bin/env bash
set -euo pipefail
build=$1
mkdir -p "$build/host"
"${HOST_CC:-gcc}" -std=gnu11 -Wall -Wextra -Werror -O2 \
    -Iarch/x86_64/include -Iarch/x86_64/uefi \
    tests/phase18/test_boot64.c arch/x86_64/uefi/elf64_load.c \
    arch/x86_64/uefi/exit_boot.c arch/x86_64/kernel/boot64_validate.c \
    -o "$build/host/test-boot64"
"$build/host/test-boot64" "$build/kernel64.elf"
