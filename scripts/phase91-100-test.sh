#!/usr/bin/env bash
set -euo pipefail
build=$1
mkdir -p "$build/host"
for name in ipc flow; do
    "${HOST_CC:-gcc}" -ffunction-sections -fdata-sections -Wl,--gc-sections -std=gnu11 -Wall -Wextra -Werror -O2 -fsanitize=undefined -fno-sanitize-recover=all -Iarch/x86_64/include "tests/phase91-100/$name.c" -o "$build/host/$name-100"
    "$build/host/$name-100"
done
