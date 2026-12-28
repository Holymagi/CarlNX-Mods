#!/usr/bin/env python3
"""manager/build.py: the Mod Manager as a program of its own, with the newest package of build/ in it. For the system it runs on:
build/program/CarlNX_Mod_Manager/. Needs requirements.txt and pyinstaller"""
import os
import sys

import PyInstaller.__main__

import mods

package = mods.find_package()
if not package:
    sys.exit("run tools/make-package.py first")
root, out = mods.ROOT, os.path.join(mods.ROOT, "build", "program")
data = {"tools/check-cs.py": "tools", "tools/story_vars.json": "tools", "checked.json": ".", "LICENSE": ".", "Carlnx-CLEO5/carlnx/src/*.cpp": "Carlnx-CLEO5/carlnx/src",
        "build/" + os.path.basename(package): "build"}
arguments = ["--noconfirm", "--clean", "--windowed", "--noupx", "--name", "CarlNX_Mod_Manager", "--collect-all", "customtkinter",
             "--distpath", out, "--workpath", os.path.join(out, "work"), "--specpath", os.path.join(out, "work")]
for name in ("argparse", "glob"):  # check-cs.py's, which PyInstaller doesn't see
    arguments += ["--hidden-import", name]
for source, folder in data.items():
    arguments += ["--add-data", os.path.join(root, *source.split("/")) + os.pathsep + folder]
PyInstaller.__main__.run(arguments + [os.path.join(root, "manager", "app.py")])
