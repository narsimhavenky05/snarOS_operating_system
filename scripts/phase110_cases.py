"""Ordered QMP interactions. A tuple input denotes literal QEMU key names."""
CASES = [
    (101, "input", "Enter your name: "),
    (101, "nani", "Hello nani!\n"),
    (102, "input raw", "Key: "),
    (102, ("z",), "Hello z!\n"),
    (102, "input hidden", "Enter your name: "),
    (102, "quiet", "Input received.\n"),
    (102, "input", "Enter your name: "),
    (102, ("ctrl-d",), "EOF\n"),
    (102, "input", "Enter your name: "),
    (102, ("ctrl-c",), "^C\n"),
    (103, "args one two", "argv[2] = two\n"),
    (104, "set nick nani", "SNAROS P30 CMD set\n"),
    (104, "export nick", "Exported.\n"),
    (104, "exec env nick", "\nnani\n"),
    (105, "hello", "Hello from snarOS user space!\n"),
    (106, "ids", " ppid=0\n"),
    (106, "exec cat /readme.txt", "snarOS storage online.\n"),
    (107, "exec echo abc | wc", "\n1 1 4\n"),
    (107, "exec cat /docs/chain.txt | wc", "\n0 1 1301\n"),
    (108, "which args", "/usr/bin/args.elf\n"),
    (108, "exec missing", "Executable not found.\n"),
    (109, "shellinfo", "Ring 3 shell\n"),
    (110, "exec fault", "Testing process isolation\n"),
    (110, "status", "SNAROS P30 CMD status\n125\n"),
    (110, "shellfault", "Kernel recovery shell. Type ushell to restart.\n"),
    (110, "ushell", "snarOS> "),
    (110, "shellinfo", "Ring 3 shell\n"),
    (110, "exec echo recovered | cat | cat | wc", "\n1 1 10\n"),
]
def verify110(serial):
    start = 0
    for phase, command, expected in CASES:
        pos = serial.find(expected, start)
        if pos < 0:
            raise ValueError(f"Phase {phase} missing output for {command}")
        start = pos + len(expected)
