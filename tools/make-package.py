#!/usr/bin/env python3
"""tools/make-package.py <version> <gta_sa.elf.symbols.txt>...: build/CarlNX-Mods_v<version>.zip, for the Mod Manager and for
copying by hand. Run make in the three folders first.

The package isn't bound to one CarlNX version. Give the symbols file of each version it's meant for: every name the plugins
need must be in all of them. tools/check-carlnx.sh checks a later version against a package that's already out."""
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


def main():
    if len(sys.argv) < 3 or not re.fullmatch(r"\d+(\.\d+)+", sys.argv[1]):
        sys.exit(__doc__)
    version, symbols = sys.argv[1], sys.argv[2:]
    sources = {path: os.path.join(ROOT, project, "carlnx", "dist", *path.split("/")) for path, project in SD_FILES.items()}
    for path, source in sources.items():
        for names in symbols if path.endswith(".asi") else ():
            subprocess.run([sys.executable, os.path.join(ROOT, LOADER, "carlnx", "sdk", "check-asi.py"), source, names, "--ours"], check=True)
    content = {path: read(source) for path, source in sources.items()}
    manifest = {
        "schema_version": 2,
        "version": version,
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
    print(f"{out}\n{len(data)} bytes, SHA-256 {sha256(data)}")


if __name__ == "__main__":
    main()
