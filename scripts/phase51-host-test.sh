#!/usr/bin/env bash
set -euo pipefail
mkdir -p "$1"
gcc -std=gnu11 -Wall -Wextra -Werror -Itests/phase24-30/mocks -Iarch/x86_64/include tests/phase51/test_shell.c arch/x86_64/platform/console64.c -o "$1/test-shell51"
"$1/test-shell51"
python3 tests/phase51/test_power.py
