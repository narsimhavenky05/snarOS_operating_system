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
