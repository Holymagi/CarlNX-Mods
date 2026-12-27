# CarlNX Mods

Drag-and-drop mods, as on PC, for [CarlNX](https://github.com/Holymagi/CarlNX) on Nintendo Switch. CarlNX itself is not
changed: its own icon still starts the game without mods.

| Folder | Makes | A player drops in |
|---|---|---|
| [`Carlnx-Ultimate-ASI-Loader`](Carlnx-Ultimate-ASI-Loader/carlnx/README.md) | `CarlNX-ASI.nro` | `.asi` plugins built for CarlNX, and `update/` files |
| [`Carlnx-modloader`](Carlnx-modloader/carlnx/README.md) | `modloader.asi` | mods in `modloader/<mod>/` |
| [`Carlnx-CLEO5`](Carlnx-CLEO5/carlnx/README.md) | `cleo.asi` | `.cs`, `.cs3` and `.cs4` scripts in `cleo/` |

Each folder's README says what works and what can't. [`docs/05-architecture.md`](docs/05-architecture.md) says how the three
work together.

**No game files are here, and none may be added.** You need your own copy of the game and a CarlNX install that works.

## Install

1. Back up `sdmc:/switch/CarlNX/user/`: your saves are there.
2. Put `gta_sa.elf.symbols.txt` next to `gta_sa.nro` in `sdmc:/switch/CarlNX/`. It must come from **the same CarlNX build**
   as the `.nro`. With a missing or wrong one the game starts without mods, and the log says why.
3. Copy `CarlNX-ASI.nro` to `sdmc:/switch/CarlNX-ASI/`.
4. Copy `modloader.asi` and `cleo.asi`, the ones you want, to `sdmc:/switch/CarlNX/`, and make the folders `modloader/` and
   `cleo/` there.
5. Start **CarlNX (mods)** by Title Takeover. The Album (applet mode) doesn't give the game enough memory.

`sdmc:/switch/CarlNX/user/asi_loader.log` says what was loaded, and why something wasn't.

Will a CLEO script work? `python3 tools/check-cs.py <script.cs>` on a PC says what in it can't.

Only install plugins and scripts from people you trust. An `.asi` is a program with the same access to the console as any
homebrew.

## Build

Needs devkitPro (devkitA64 and libnx), Python 3, and a CarlNX checkout for the game's headers: the same version that the
mods will run on.

```sh
export DEVKITPRO=/opt/devkitpro
export CARLNX=/full/path/to/CarlNX      # not needed if it's in this folder, named CarlNX

make -C Carlnx-Ultimate-ASI-Loader/carlnx
make -C Carlnx-modloader/carlnx
make -C Carlnx-CLEO5/carlnx
```

The results are in each `carlnx/dist/`. The three folders must keep their names and stay next to each other: the
Makefiles find the loader's `sdk/` by its path.

Then check that the game has every name the plugins need. Both must say `0 bad`:

```sh
check=Carlnx-Ultimate-ASI-Loader/carlnx/sdk/check-asi.py
python3 $check Carlnx-modloader/carlnx/dist/switch/CarlNX/modloader.asi gta_sa.elf.symbols.txt --ours
python3 $check Carlnx-CLEO5/carlnx/dist/switch/CarlNX/cleo.asi gta_sa.elf.symbols.txt --ours
```

After each new CarlNX version, build the plugins again. The check finds a function that is gone, but not a structure whose
layout changed.

All three build in the `devkitpro/devkita64` container on Linux, and on Windows in devkitPro's MSYS2 shell. On Windows, write `CARLNX` as `/c/full/path/to/CarlNX`, with no spaces in it. `make -j8` is faster.
[`docs/README.md`](docs/README.md) has the container tools.

### Package

```sh
python3 tools/make-package.py 0.8.1 /full/path/to/CarlNX/build/switch      # on Windows: py -3 tools/make-package.py ...
```

This makes `build/CarlNX-Mods_v0.8.1.zip` from the three `dist/` folders. CarlNX's PC installer (v0.8.1 or later) takes it when
it's extracted next to the installer. A package is only for the `gta_sa.nro` and `gta_sa.elf.symbols.txt` in that build folder,
so they must be the released ones: the installer refuses any other.

### Tests

- `make test` in Mod Loader and CLEO needs the PC's `g++`.
- `make test` in the ASI loader needs `aarch64-linux-gnu-gcc` and `qemu-aarch64`.

## Tested

On a real Switch (V2, handheld, Atmosphère 1.12.2, HOS 23.0.1) and in the Citron emulator, with CarlNX v0.8.0 built from its
tag. Not tested: docked, other controllers, sessions of hours, and most mods there are.

CLEO runs RZL-Trainer 5.0.1 on that Switch, unchanged, also with the
[files a script can't change](Carlnx-CLEO5/carlnx/README.md#files-a-script-cant-change).

## Credits

- **[FuraHan](https://github.com/FuraHan)**: author of the ASI loader, Mod Loader and CLEO for CarlNX
- **[Holymagi](https://github.com/Holymagi)**: CarlNX, and this repository

They follow these projects for PC:

- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) by ThirteenAG
- [Mod Loader](https://github.com/thelink2012/modloader) by LINK/2012
- [CLEO](https://github.com/cleolibrary/CLEO5) by Seemann, Alien, Deji and Miran

## Licence

Copyright (C) 2026 FuraHan and contributors.

This repository is free software under the GNU General Public License, version 3 or (at your option) any later version: see
[LICENSE](LICENSE). It comes with no warranty. CarlNX, whose headers the plugins are built with, has the same licence.

The projects it follows are under the MIT License, and their notices stay with the code:

| Project | Copyright | Notice |
|---|---|---|
| Ultimate ASI Loader | 2023 ThirteenAG | [`license`](Carlnx-Ultimate-ASI-Loader/license) |
| Mod Loader | 2013-2015 Denilson das Mercês Amorim (LINK/2012) | [`LICENSE`](Carlnx-modloader/LICENSE) |
| CLEO | 2007-2023 Seemann, Alien, Deji and Miran | [`LICENSE.md`](Carlnx-CLEO5/LICENSE.md) |

This is an unofficial fan project, not connected with Rockstar Games, Take-Two Interactive or Nintendo.
