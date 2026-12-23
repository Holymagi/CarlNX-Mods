#!/usr/bin/env python3
"""CarlNX is developed on Windows: links each include spelled in another case to the file it means. Run on a
throwaway overlay of the clone (build-carlnx.sh), never on the clone."""
import os
import re
import sys

INCLUDE = re.compile(rb'^\s*#\s*include\s*"([^"]+)"', re.M)


def find(folder, parts):
    for part in parts:
        if part in ("..", ".") or os.path.exists(os.path.join(folder, part)):
            folder = os.path.join(folder, part)
            continue
        try:
            match = [name for name in os.listdir(folder) if name.lower() == part.lower()]
        except (FileNotFoundError, NotADirectoryError):
            return
        if not match:
            return
        os.symlink(match[0], os.path.join(folder, part))
        print(f"fix-include-case: {os.path.join(folder, part)} -> {match[0]}")
        folder = os.path.join(folder, part)


root = sys.argv[1]
for sub in ("src", "port/linux"):
    for folder, _, files in os.walk(os.path.join(root, sub)):
        for name in files:
            if name.lower().endswith((".c", ".cpp", ".h", ".hpp", ".inl")):
                with open(os.path.join(folder, name), "rb") as f:
                    text = f.read()
                for include in INCLUDE.findall(text):
                    path = include.decode("latin-1").replace("\\", "/")
                    if not os.path.exists(os.path.join(folder, path)):
                        find(folder, path.split("/"))
