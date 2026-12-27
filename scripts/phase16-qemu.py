#!/usr/bin/env python3
"""Headless QEMU BIOS acceptance, bounded waits, diagnostics retained."""
import argparse
import json
import os
from pathlib import Path
import re
import socket
import sys
import shutil
import subprocess
import tempfile
import time

MARKERS = ["SNAROS P16 BOOT", "CHECK IDT OK", "CHECK PMM OK", "CHECK VMM OK",
           "CHECK HEAP OK", "CHECK TASK OK", "CHECK PIC PIT PS2 OK",
           "CHECK SCHED OK", "CHECK SYNC OK", "SNAROS P16 READY"]
FAULTS = {1: (6, 0, None), 2: (0, 0, None), 3: (13, 0x18, None),
          4: (14, 0, 0), 5: (14, 3, 0x40000000), 6: (14, 2, 0x42c00000)}
HEALTH = re.compile(r"^HEALTH ticks=(\d+) a=(\d+) b=(\d+) irq1=(\d+) "
                    r"events=(\d+) switches=(\d+) preempt=(\d+) live=(\d+)$", re.M)


def need(ok, reason):
    if not ok:
        raise RuntimeError(reason)


def samples(text):
    return [dict(zip(("ticks", "a", "b", "irq1", "events", "switches", "preempt", "live"),
                     map(int, match))) for match in HEALTH.findall(text)]


def check_fault(text, case):
    vector, error, cr2 = FAULTS[case]
    need("SNAROS P16 PANIC" in text and "SNAROS P16 HALTED" in text,
         "missing complete panic")
    need("SNAROS P16 READY" not in text, "negative test reached READY")
    need(f"VECTOR=0x{vector:08X}" in text and f"ERROR=0x{error:08X}" in text,
         "unexpected exception vector or error code")
    if cr2 is not None:
        need(f"CR2=0x{cr2:08X}" in text, "unexpected CR2 address")


def send_key(path):
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as sock:
        sock.settimeout(3)
        sock.connect(path)
        with sock.makefile("rwb", buffering=0) as io:
            need("QMP" in json.loads(io.readline()), "QMP greeting missing")
            for cmd in ({"execute": "qmp_capabilities"},
                        {"execute": "human-monitor-command",
                         "arguments": {"command-line": "sendkey a"}}):
                io.write((json.dumps(cmd) + "\n").encode())
                for _ in range(32):
                    line = io.readline()
                    need(line, "QMP disconnected")
                    reply = json.loads(line)
                    if "error" in reply:
                        raise RuntimeError(str(reply["error"]))
                    if "return" in reply:
                        need(not reply["return"], f"unexpected QMP return: {reply}")
                        break
                else:
                    raise RuntimeError("QMP did not return")


def timeout_snapshot(path, log, elf):
    print("\n=== CI TIMEOUT SNAPSHOT ===", file=sys.stderr)
    print(log.read_text(errors="replace") if log.exists() else "(no serial log)", file=sys.stderr)
    commands = ["info registers", "info pic", "info irq"]
    try:
        wanted = {"tick_count", "preempt_depth", "task_current_slot",
                  "task_runtime_enabled", "task_probe_entered",
                  "task_probe_release", "task_preemptions",
                  "task_deferred_ticks", "task_idle_ticks"}
        symbols = subprocess.check_output(
            ["nm", "-n", str(elf)], text=True, timeout=3
        )
        for line in symbols.splitlines():
            fields = line.split()
            if len(fields) == 3 and fields[2] in wanted:
                commands.append("xp /1wx 0x" + fields[0])
                print(fields[2] + " = address 0x" + fields[0], file=sys.stderr)
    except (OSError, subprocess.SubprocessError):
        pass
    try:
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as sock:
            sock.settimeout(3)
            sock.connect(path)
            with sock.makefile("rwb", buffering=0) as io:
                need("QMP" in json.loads(io.readline()), "QMP greeting missing")
                def request(command, arguments=None):
                    msg = {"execute": command}
                    if arguments is not None:
                        msg["arguments"] = arguments
                    io.write((json.dumps(msg) + "\n").encode())
                    for _ in range(32):
                        reply = json.loads(io.readline())
                        if "error" in reply:
                            raise RuntimeError(str(reply["error"]))
                        if "return" in reply:
                            return reply["return"]
                    raise RuntimeError("No QMP response")
                request("qmp_capabilities")
                request("stop")
                for cmd in commands:
                    print(cmd + ": " + str(request(
                        "human-monitor-command", {"command-line": cmd}
                    )), file=sys.stderr)
    except (OSError, ValueError, RuntimeError) as exc:
        print("Snapshot error:", exc, file=sys.stderr)
    print("=== END CI TIMEOUT SNAPSHOT ===", file=sys.stderr)


def run_local(image, log, case, ram, timeout, elf):
    qemu = os.environ.get("QEMU", "qemu-system-i386")
    log.parent.mkdir(parents=True, exist_ok=True)
    log.unlink(missing_ok=True)
    start = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="snaros16-") as tmp:
        qmp = str(Path(tmp) / "qmp.sock")
        argv = [qemu, "-machine", "pc", "-accel", "tcg", "-smp", "1", "-m", ram,
                "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown",
                "-serial", f"file:{log.resolve()}", "-qmp", f"unix:{qmp},server=on,wait=off",
                "-drive", f"format=raw,file={image.resolve()},if=ide,snapshot=on"]
        with log.with_suffix(".qemu.log").open("wb") as stderr:
            proc = subprocess.Popen(argv, stdin=subprocess.DEVNULL, stdout=stderr, stderr=stderr)
            try:
                ready_time = None
                before = None
                while time.monotonic() - start < timeout:
                    text = log.read_text(errors="replace") if log.exists() else ""
                    need(proc.poll() is None, f"QEMU exited ({proc.returncode})")
                    if case:
                        if "SNAROS P16 HALTED" in text:
                            check_fault(text, case)
                            return {"case": case, "ram": ram, "status": "PASS"}
                    else:
                        need("SNAROS P16 PANIC" not in text, "unexpected kernel panic")
                        if "SNAROS P16 READY" in text:
                            if ready_time is None:
                                ready_time = time.monotonic() - start
                                pos = -1
                                for mark in MARKERS:
                                    pos = text.find(mark, pos + 1)
                                    need(pos >= 0, f"boot checkpoint missing/out of order: {mark}")
                            health = samples(text)
                            if before is None and len(health) >= 2:
                                first, last = health[0], health[-1]
                                need(all(last[k] > first[k] for k in
                                         ("ticks", "a", "b", "switches", "preempt")),
                                     "workers or timer not progressing")
                                need(last["live"] == 3, "unexpected live task count")
                                before = last
                                send_key(qmp)
                            elif before is not None and health:
                                last = health[-1]
                                if all(last[k] > before[k] for k in
                                       ("ticks", "a", "b", "switches", "preempt", "irq1", "events")):
                                    need(last["live"] == 3, "unexpected live task count")
                                    return {"case": 0, "ram": ram, "status": "PASS",
                                            "host_seconds_to_ready": round(ready_time, 3),
                                            "before_key": before, "after_key": last}
                    time.sleep(0.1)
                timeout_snapshot(qmp, log, elf)
                raise RuntimeError(f"timeout waiting for boot, fault, or progress (see {log})")
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        proc.wait()



def run(image, log, case, ram, timeout):
    log.parent.mkdir(parents=True, exist_ok=True)
    log.unlink(missing_ok=True)
    log.with_suffix(".qemu.log").unlink(missing_ok=True)

    with tempfile.TemporaryDirectory(
        prefix="snaros16-io-", dir="/tmp"
    ) as tmp:
        local_image = Path(tmp) / "snarOS.img"
        local_log = Path(tmp) / log.name
        shutil.copyfile(image, local_image)

        try:
            return run_local(
                local_image, local_log, case, ram, timeout, image.with_name("kernel.elf")
            )
        finally:
            for src in (local_log, local_log.with_suffix(".qemu.log")):
                if src.exists():
                    shutil.copyfile(src, log.parent / src.name)

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("image", type=Path)
    parser.add_argument("log", type=Path)
    parser.add_argument("--case", type=int, choices=range(7), default=0)
    parser.add_argument("--ram", default="128M")
    parser.add_argument("--timeout", type=int, default=60)
    args = parser.parse_args()
    try:
        print(json.dumps(run(args.image, args.log, args.case, args.ram, args.timeout), indent=2))
    except (OSError, RuntimeError, ValueError) as exc:
        parser.exit(1, f"QEMU REGRESSION FAIL: {exc}\n")
