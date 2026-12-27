#!/usr/bin/env bash
set -euo pipefail
build=$1
mkdir -p "$build/host"
"${HOST_CC:-gcc}" -std=gnu11 -Wall -Wextra -Werror -O2 -fsanitize=undefined -fno-sanitize-recover=all \
    -Iarch/x86_64/include tests/phase21/test_vmm64.c arch/x86_64/memory/vmm64.c -o "$build/host/test-vmm64"
"$build/host/test-vmm64"
python3 tests/phase21/test_runner.py
python3 tests/phase21/test_relocated.py "$build/kernel64.elf"
