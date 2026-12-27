#!/usr/bin/env python3
"""tools/make-package.py <version> <CarlNX build folder>: build/CarlNX-Mods_v<version>.zip, for CarlNX's PC installer and
for copying by hand. Run make in the three folders first.

The build folder has gta_sa.nro, gta_sa.elf and gta_sa.elf.symbols.txt, the ones that are released. The plugins use the
game's own functions and classes, so a package is for that one build: carlnx_mods.json has the SHA-256 of its .nro and
symbols, and of each file here, and the installer refuses any other."""
import hashlib
import json
import os
import re
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOADER, MODLOADER, CLEO = "Carlnx-Ultimate-ASI-Loader", "Carlnx-modloader", "Carlnx-CLEO5"
# what goes on the SD card, and where it comes from: a file that make forgot stops the package
SD_FILES = {
    "switch/CarlNX-ASI/CarlNX-ASI.nro": LOADER,
    "switch/CarlNX/modloader.asi": MODLOADER,
    "switch/CarlNX/modloader/modloader.ini": MODLOADER,
    "switch/CarlNX/cleo.asi": CLEO,
}
NOTICES = {
    "README.md": "README.md",
    "LICENSE": "LICENSE",
    "licenses/Ultimate-ASI-Loader.txt": LOADER + "/license",
    "licenses/modloader.txt": MODLOADER + "/LICENSE",
    "licenses/CLEO5.md": CLEO + "/LICENSE.md",
}


def read(path):
    with open(path, "rb") as file:
        return file.read()


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def check_game(folder):
    """The three files must be of one build. Returns the hashes for carlnx_mods.json"""
    nro, elf, symbols = (read(os.path.join(folder, n)) for n in ("gta_sa.nro", "gta_sa.elf", "gta_sa.elf.symbols.txt"))
    if sha256(elf).encode() not in symbols.split(b"\n", 1)[0]:
        sys.exit("gta_sa.elf.symbols.txt isn't gta_sa.elf's")
    build_id = nro[0x40:0x54]  # the .nro's header has the .elf's
    if nro[0x10:0x14] != b"NRO0" or not any(build_id) or build_id not in elf:
        sys.exit("gta_sa.nro isn't made from gta_sa.elf")
    return {"gta_sa.nro": sha256(nro), "gta_sa.elf.symbols.txt": sha256(symbols)}


def main():
    if len(sys.argv) != 3 or not re.fullmatch(r"\d+(\.\d+)+", sys.argv[1]):
        sys.exit(__doc__)
    version, folder = sys.argv[1:]
    game = check_game(folder)
    sources = {path: os.path.join(ROOT, project, "carlnx", "dist", *path.split("/")) for path, project in SD_FILES.items()}
    for path, source in sources.items():
        if path.endswith(".asi"):
            subprocess.run([sys.executable, os.path.join(ROOT, LOADER, "carlnx", "sdk", "check-asi.py"), source,
                            os.path.join(folder, "gta_sa.elf.symbols.txt"), "--ours"], check=True)
    content = {path: read(source) for path, source in sources.items()}
    manifest = {
        "schema_version": 1,
        "version": version,
        "game": game,
        "files": [{"path": path, "sha256": sha256(data)} for path, data in sorted(content.items())],
    }
    content["carlnx_mods.json"] = (json.dumps(manifest, indent=2) + "\n").encode()
    content.update((path, read(os.path.join(ROOT, *source.split("/")))) for path, source in NOTICES.items())
    content["switch/CarlNX/cleo/"] = b""  # CLEO does nothing without its folder

    name = f"CarlNX-Mods_v{version}"
    out = os.path.join(ROOT, "build", name + ".zip")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as package:
        for path, data in sorted(content.items()):
            # always the same date, so that the same files make the same .zip
            entry = zipfile.ZipInfo(f"{name}/{path}", (2026, 1, 1, 0, 0, 0))
            entry.create_system = 3
            entry.external_attr = (0o40755 << 16 | 0x10) if path.endswith("/") else 0o100644 << 16
            entry.compress_type = zipfile.ZIP_STORED if path.endswith("/") else zipfile.ZIP_DEFLATED
            package.writestr(entry, data)
    data = read(out)
    print(f"{out}\n{len(data)} bytes, SHA-256 {sha256(data)}\nfor gta_sa.nro {game['gta_sa.nro']}")


if __name__ == "__main__":
    main()
