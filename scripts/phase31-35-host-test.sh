#!/usr/bin/env bash
set -euo pipefail
build=$1
mkdir -p "$build/host"
"${HOST_CC:-gcc}" -std=gnu11 -Wall -Wextra -Werror -O2 -fsanitize=undefined -fno-sanitize-recover=all -Iarch/x86_64/include tests/phase31-35/test_user64.c arch/x86_64/platform/user64_memory.c arch/x86_64/platform/user64_elf.c -o "$build/host/test-user64"
"$build/host/test-user64" "$build/user/hello.elf"
python3 tests/phase31-35/test_runner.py
