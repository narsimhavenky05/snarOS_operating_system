#!/usr/bin/env bash
set -euo pipefail
build=$1
mkdir -p "$build/host"
"${HOST_CC:-gcc}" -std=gnu11 -Wall -Wextra -Werror -O2 -fsanitize=undefined -fno-sanitize-recover=all \
    -Iarch/x86_64/include tests/phase20/test_pmm64.c arch/x86_64/memory/pmm64.c \
    -o "$build/host/test-pmm64"
"$build/host/test-pmm64"
python3 tests/phase20/test_runner.py
python3 tests/phase20/test_relocated.py "$build/kernel64.elf"
