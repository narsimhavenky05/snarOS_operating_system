#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf -- "$out"' EXIT
gcc_bin=${HOST_CC:-gcc}
flags=(-std=gnu11 -O2 -Wall -Wextra -Werror -no-pie)
for test in test-vmm test-heap test-scheduler test-sync; do
    "$gcc_bin" "${flags[@]}" "tests/phase16/$test.c" -o "$out/$test"
    timeout 60s "$out/$test"
done
"$gcc_bin" "${flags[@]}" -DSNAROS_TEST -c kernel/terminal.c -o "$out/terminal.o"
"$gcc_bin" "${flags[@]}" tests/phase16/test-devices.c "$out/terminal.o" -o "$out/test-devices"
timeout 60s "$out/test-devices"
"$gcc_bin" "${flags[@]}" tests/phase16/test-serial.c -o "$out/test-serial"
timeout 60s "$out/test-serial"
echo "HOST REGRESSIONS PASS (simulated CPU/device hooks, not real IRQ execution)"
