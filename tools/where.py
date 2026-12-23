#!/usr/bin/env python3
"""tools/where.py <log of tools/run-headless.sh>: the functions in a crash's addresses"""
import bisect, os, re, sys
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
symbols = sorted((int(line[:8], 16), line[9:].split("\t")[0].strip()) for line in open(root + "/build/arm64/gta_sa.symbols.txt") if line[0] != "#")
for line in open(sys.argv[1], errors="replace"):
    found = re.search(r"gta_sa\(\+0x([0-9a-f]+)\)", line)
    if found:
        address = int(found[1], 16)
        start, name = symbols[bisect.bisect_right(symbols, (address, "~")) - 1]
        print(f"{address:x} {name}+0x{address - start:x}")
    elif "signal" in line or "(+0x" in line:
        print(line.strip())
