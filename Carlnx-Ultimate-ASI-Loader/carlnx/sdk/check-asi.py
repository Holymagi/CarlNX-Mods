#!/usr/bin/env python3
"""check-asi.py <plugin.asi> <gta_sa symbols file> [--ours]: the names the plugin needs that this CarlNX doesn't have.
--ours: also refuses any graphics function, so that CarlNX can change its renderer without a new build of the plugin."""
import os
import re
import struct
import sys

data = open(sys.argv[1], "rb").read()
phoff, phnum = struct.unpack_from("<Q", data, 32)[0], struct.unpack_from("<H", data, 56)[0]
segments = [struct.unpack_from("<IIQQQQQQ", data, phoff + 56 * i) for i in range(phnum)]


def at(address):
    return next(address - s[3] + s[2] for s in segments if s[0] == 1 and s[3] <= address < s[3] + s[5])


dynamic = next(s for s in segments if s[0] == 2)
tags = dict(struct.unpack_from("<QQ", data, dynamic[2] + i) for i in range(0, dynamic[5], 16))
count = struct.unpack_from("<I", data, at(tags[4]) + 4)[0]
needed = []
for i in range(1, count):
    name, info, _, section = struct.unpack_from("<IBBH", data, at(tags[6]) + 24 * i)
    if not section and info >> 4 != 2:
        start = at(tags[5]) + name
        needed.append(data[start:data.index(b"\0", start)].decode())
seen = {}
for line in open(sys.argv[2]):
    if line[0] != "#":
        address, name = line.rstrip("\n").split("\t")[0].split(" ", 1)
        seen.setdefault(name, set()).add(address)
loader = {"asi_hook", "asi_sym", "asi_log", "asi_game_root", "asi_override_files", "asi_menu_text", "__cxa_atexit"}
loader |= set(re.findall(r"X\((\w+)\)", open(os.path.join(os.path.dirname(__file__), "../loader/lend.c")).read()))
bad = [f"{n}: {'several of that name' if n in seen else 'not in the game'}" for n in needed
       if n not in loader and len(seen.get(n, ())) != 1]
if "--ours" in sys.argv:
    bad += [f"{n}: a graphics function" for n in needed if re.match(r"(gl[A-Z]|egl[A-Z]|dk[A-Z]|nouveau|nvgl)", n)]
print(f"{sys.argv[1]}: {len(needed)} names needed, {len(bad)} bad")
print("".join(f"  {b}\n" for b in bad), end="")
sys.exit(bool(bad))
