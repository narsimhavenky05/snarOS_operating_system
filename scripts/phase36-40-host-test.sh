#!/usr/bin/env bash
set -euo pipefail
build=$1
mkdir -p "$build/host"
"${HOST_CC:-gcc}" -std=gnu11 -Wall -Wextra -Werror -O2 -fsanitize=undefined -fno-sanitize-recover=all -Iarch/x86_64/include tests/phase36-40/test_storage.c arch/x86_64/storage/{pci64,block64,virtqueue64,partition64,fat64,vfs64,stream64}.c arch/x86_64/platform/user64_elf.c -o "$build/host/test-storage64"
"$build/host/test-storage64" "$build/snarOS-data-raw.img" "$build/user/hello.elf"
python3 tests/phase36-40/test_runner.py
