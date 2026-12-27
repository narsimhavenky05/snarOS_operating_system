#!/usr/bin/env bash
set -euo pipefail
build=$1
mkdir -p "$build/host"
"${HOST_CC:-gcc}" -std=gnu11 -Wall -Wextra -Werror -O2 -fsanitize=undefined -fno-sanitize-recover=all -Iarch/x86_64/include tests/phase24-30/test_platform.c arch/x86_64/platform/acpi64.c arch/x86_64/platform/key64.c -o "$build/host/test-platform64"
"$build/host/test-platform64"
python3 tests/phase24-30/test_runner.py
"${HOST_CC:-gcc}" -std=gnu11 -Wall -Wextra -Werror -O2 -fsanitize=undefined -fno-sanitize-recover=all -Itests/phase24-30/mocks -Iarch/x86_64/include tests/phase24-30/test_console.c arch/x86_64/platform/console64.c -o "$build/host/test-console64"
"$build/host/test-console64"
