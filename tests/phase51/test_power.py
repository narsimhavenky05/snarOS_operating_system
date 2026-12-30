import runpy
import tempfile
from pathlib import Path
from unittest.mock import patch

module = runpy.run_path("scripts/phase18-qemu.py")
with tempfile.TemporaryDirectory() as tmp:
    log = Path(tmp)/"serial"
    def launch(cmd):
        assert "-no-shutdown" not in cmd and "isa-debug-exit,iobase=0xf4,iosize=0x04" in cmd
        code, marker = next(events)
        log.write_text(marker+"\n")
        return code
    with patch.object(module["safety"],"checkpoint") as check, patch("subprocess.call",launch):
        events = iter([(35,"SNAROS P51 REBOOT"),(33,"SNAROS P51 SHUTDOWN"),(35,"")])
        def run():
            return module["interactive"](["qemu","-no-shutdown"],log,"disk","template")
        assert run()==0 and check.call_count==2
        assert run()==35
print("PASS: simulated QEMU restart, shutdown and missing marker")
