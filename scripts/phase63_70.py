"""Checks shared by the live keyboard driver test and the final report."""
import zlib

CHAIN = ("ABCDEFGHIJKLMNOPQRSTUVWXYZ" * 50) + "A"
README = "snarOS storage online."
CHECKS = {
    63: ("streaming file commands", [
        ("cat /docs/chain.txt", CHAIN),
        ("wc /docs/chain.txt", "Lines: 0 Words: 1 Bytes: 1301"),
        ("crc32 /docs/chain.txt", f"CRC32: {zlib.crc32(CHAIN.encode()):08x}")]),
    64: ("head", [("head 1 /readme.txt", README)]),
    65: ("tail", [("tail 1 /readme.txt", README)]),
    66: ("grep", [("grep storage /readme.txt", README)]),
    67: ("cmp", [("cmp /readme.txt /docs/empty.txt", "Different at offset 0")]),
    68: ("hexdump", [("hexdump /readme.txt", "00000000 73 6e 61 72 4f 53")]),
    69: ("strings", [("strings /readme.txt", README)]),
    70: ("find", [("find / chain", "/DOCS/CHAIN.TXT")]),
}

def proof(command, output):
    return "SNAROS P30 CMD " + command.split()[0] + "\n" + output

CHECKS.update({
    71: ("session variables", [("set n 7", ""), ("get n", "7\n")]),
    72: ("environment", [("env", "n=7\n")]),
    73: ("expansion", [("echo $n", "7\n")]),
    74: ("arithmetic", [("calc 9 - 5", "4\n")]),
    75: ("computed assignments", [("let n n - 2", "5\n")]),
    76: ("comparisons", [("test n gt 2", "true\n")]),
    77: ("conditions", [("if n ge 5 get n", "SNAROS P30 CMD get\n5\n")]),
    78: ("bounded loops", [("repeat 2 get n", "SNAROS P30 CMD get\n5\n"*2)]),
    79: ("assertions", [("assert n lt 1", "Assertion failed.\n")]),
    80: ("script diagnostics", [("source /fail80.sh", "SNAROS P30 CMD assert\nAssertion failed.\nScript error at line 1\n")]),
})

CHECKS.update({
    81: ("text streams", [("echo stream | upper", "STREAM\n")]),
    82: ("pipelines", [("echo a b | upper | wc", "1 2 4\n")]),
    83: ("input redirection", [("wc < /readme.txt", "1 3 23\n")]),
    84: ("command status", [("test a eq b", "false\n"), ("status", "1\n")]),
    85: ("logical chains", [("test a eq b || echo fallback", "false\nSNAROS P30 CMD echo\nfallback\n"),
                            ("test a eq a && echo yes", "true\nSNAROS P30 CMD echo\nyes\n")]),
    86: ("background launch", [("run /bin/hello.elf &", "Job 2 launched\n"),
                               ("wait 2", "Hello from Ring 3 snarOS!\nJob exit: 42\n")]),
    87: ("job listing", [("start /bin/hello.elf", "Job 2 stopped\n"),
                         ("jobs", "JOB STATE PROGRAM\n2 stopped /bin/hello.elf\n"),
                         ("ps", "ID STATE RUNS TYPE\n")]),
    88: ("termination", [("kill 1", "Job failed.\n"), ("kill 2", "Terminated.\n")]),
    89: ("job control", [("start /bin/hello.elf", "Job 2 stopped\n"),
                         ("bg 2", "Resumed.\n"), ("fg 2", "Hello from Ring 3 snarOS!\nJob exit: 42\n")]),
    90: ("integrated shell", [("cat < /readme.txt | grep storage | wc && echo verified",
                              "1 3 23\nSNAROS P30 CMD echo\nverified\n")]),
})

CHECKS.update({
    91: ("descriptor isolation", [("run emit | run copy", "hello from pipe\nPipeline exit: 0\n")]),
    92: ("standard streams", [("run err | run count", "hello from pipe\n0\nPipeline exit: 0\n")]),
    93: ("anonymous pipes", [("run emit | run count", "16\nPipeline exit: 0\n")]),
    94: ("blocking and wakeup", [("run burst | run count", "8192\nPipeline exit: 0\n")]),
    95: ("handle inheritance", [("run emit | run upper | run copy", "HELLO FROM PIPE\nPipeline exit: 0\n")]),
    96: ("EOF and peer close", [("run burst | run drop", "Pipeline exit: 0\n")]),
    97: ("parent ownership", [("run emit | run upper", "HELLO FROM PIPE\nPipeline exit: 0\n")]),
    98: ("child collection", [("run emit | run /readme.txt", "Pipeline exit: 125\n"),
                              ("run emit | run count", "16\nPipeline exit: 0\n")]),
    99: ("pipeline rollback", [("run /bin/hello.elf | run upper", "HELLO FROM RING 3 SNAROS!\nPipeline exit: 0\n")]),
    100: ("stream integration", [("run burst | run copy | run copy | run count", "8192\nPipeline exit: 0\n")]),
})
