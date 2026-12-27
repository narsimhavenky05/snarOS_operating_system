#!/usr/bin/env bash
set -euo pipefail
build=$1
mkdir -p "$build/host"
common=(-std=gnu11 -Wall -Wextra -Werror -O2 -fsanitize=undefined -fno-sanitize-recover=all -Iarch/x86_64/include)
"${HOST_CC:-gcc}" "${common[@]}" tests/phase22/test_heap64.c arch/x86_64/memory/heap64.c -o "$build/host/test-heap64"
"$build/host/test-heap64"
"${HOST_CC:-gcc}" "${common[@]}" tests/phase23/test_apic64.c arch/x86_64/cpu/apic64.c -o "$build/host/test-apic64"
"$build/host/test-apic64"
python3 tests/phase23/test_runner.py
python3 tests/phase22/test_relocated.py "$build/kernel64.elf"
