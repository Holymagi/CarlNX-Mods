#!/usr/bin/env python3
"""manager/build.py [folder]: the Mod Manager as a program of its own, with the newest package of build/ in it. For the system it runs on:
build/program/CarlNX_Mod_Manager/, or in that folder. Needs requirements.txt and pyinstaller"""
import os
import sys

import PyInstaller.__main__

import mods

package = mods.find_package()
if not package:
    sys.exit("run tools/make-package.py first")
root = mods.ROOT
out = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(root, "build", "program")
data = {"tools/check-cs.py": "tools", "tools/story_vars.json": "tools", "manager/icon.png": "manager", "manager/icon.ico": "manager",
        "checked.json": ".", "LICENSE": ".", "Carlnx-CLEO5/carlnx/src/*.cpp": "Carlnx-CLEO5/carlnx/src",
        "build/" + os.path.basename(package): "build"}
arguments = ["--noconfirm", "--clean", "--windowed", "--noupx", "--name", "CarlNX_Mod_Manager", "--icon", os.path.join(root, "manager", "icon.ico"), "--collect-all", "customtkinter",
             "--distpath", out, "--workpath", os.path.join(out, "work"), "--specpath", os.path.join(out, "work")]
for name in ("argparse", "glob"):  # check-cs.py's, which PyInstaller doesn't see
    arguments += ["--hidden-import", name]
for source, folder in data.items():
    arguments += ["--add-data", os.path.join(root, *source.split("/")) + os.pathsep + folder]
PyInstaller.__main__.run(arguments + [os.path.join(root, "manager", "app.py")])
