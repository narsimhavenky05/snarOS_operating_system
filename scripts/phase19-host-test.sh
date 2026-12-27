#!/usr/bin/env bash
set -euo pipefail
build=${1:?build directory required}
mkdir -p "$build/host"
"${HOST_CC:-gcc}" -std=gnu11 -Wall -Wextra -Werror -O2 -Iarch/x86_64/include \
  tests/phase19/test_cpu64.c arch/x86_64/cpu/descriptors.c -o "$build/host/phase19-cpu"
"$build/host/phase19-cpu"
python3 tests/phase19/test_runner.py
