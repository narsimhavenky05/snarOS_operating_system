#!/usr/bin/env bash
set -euo pipefail
b=$1
mkdir -p "$b/host"
a=arch/x86_64
c=("${HOST_CC:-gcc}" -std=gnu11 -O2 -Wall -Wextra -Werror -fno-builtin -ffunction-sections -fdata-sections -Wl,--gc-sections -I"$a/include" -Iuser/u110)
t=tests/phase101-110
"${c[@]}" "$t/bridge.c" "$a/platform/key64.c" "$a/platform/edit55.c" -o "$b/host/tty110"
"$b/host/tty110"
"${c[@]}" "$t/runtime.c" -o "$b/host/rt110"
"$b/host/rt110"
"${c[@]}" "$t/images.c" "$a/platform/user64_elf.c" -o "$b/host/images110"
"$b/host/images110" "$b"/u110/*.elf
"${c[@]}" "$t/apps.c" -o "$b/host/apps110"
"$b/host/apps110"
echo 'PHASE 101-110 HOST PASS'
