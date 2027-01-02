#!/usr/bin/env bash
set -euo pipefail
build=$1
mkdir -p "$build/host"
"${HOST_CC:-gcc}" -ffunction-sections -fdata-sections -Wl,--gc-sections -std=gnu11 -Wall -Wextra -Werror -O2 -fsanitize=undefined -fno-sanitize-recover=all -Iarch/x86_64/include tests/phase41-45/test_write.c arch/x86_64/storage/{block64,partition64,virtqueue64,fat64,vfs64,storage64,stream64,fileops64}.c arch/x86_64/platform/{fd64,user64_elf,key64,edit55,shell55}.c -o "$build/host/test-write64"
"$build/host/test-write64" "$build/snarOS-data.img" "$build/user/fstest.elf" "$build/host/mutated.img"
python3 tests/phase41-45/test_runner.py
"${HOST_CC:-gcc}" -ffunction-sections -fdata-sections -Wl,--gc-sections -std=gnu11 -Wall -Wextra -Werror -O2 -fsanitize=undefined -fno-sanitize-recover=all -Iarch/x86_64/include tests/phase81-90/scheduler.c -o "$build/host/scheduler90"
"$build/host/scheduler90"
echo 'PASS: Phase 90 scheduler transitions and output bounds'
