<div align="center">

<img src="docs/logo.jpg" alt="CarlNX Mods logo" width="420">

<h1>CarlNX Mods</h1>

<p>
  <b>CLEO, Mod Loader and an ASI loader for <a href="https://github.com/Holymagi/CarlNX">CarlNX</a> on Nintendo Switch</b><br>
  Free and open source. You bring your own game files.
</p>

<p>
  <a href="#installation">Installation</a> •
  <a href="#carlnx-versions">CarlNX versions</a> •
  <a href="#build">Build</a> •
  <a href="#tested">Tested</a> •
  <a href="#credits">Credits</a>
</p>

</div>

---

CarlNX Mods lets you drop mods into folders on the SD card, as on PC. It doesn't change CarlNX: the normal CarlNX icon still starts the game without mods.

| Folder | Makes | You can add |
| :--- | :--- | :--- |
| [`Carlnx-Ultimate-ASI-Loader`](Carlnx-Ultimate-ASI-Loader/carlnx/README.md) | `CarlNX-ASI.nro` | `.asi` plugins built for CarlNX, and `update/` files |
| [`Carlnx-modloader`](Carlnx-modloader/carlnx/README.md) | `modloader.asi` | Mods in `modloader/<mod>/` |
| [`Carlnx-CLEO5`](Carlnx-CLEO5/carlnx/README.md) | `cleo.asi` | `.cs`, `.cs3` and `.cs4` scripts in `cleo/` |

Each folder's README says what works and what can't. [`docs/05-architecture.md`](docs/05-architecture.md) explains how the three work together.

> [!WARNING]
> **No game files are included, and none may be added.** You need your own copy of the game and a working CarlNX install.

## Installation

### With the CarlNX Mod Manager (Windows and Linux)
The [Mod Manager](manager/README.md) installs all three tools. It takes PC mods as you downloaded them, puts their files in the right folders and gives their keys Switch buttons.

### By hand
1. Back up `sdmc:/switch/CarlNX/user/`. Your saves are there.
2. Put `gta_sa.elf.symbols.txt` next to `gta_sa.nro` in `sdmc:/switch/CarlNX/`. Both must come from **the same CarlNX release**. If the file is missing or wrong, the game starts without mods and the log says why.
3. Copy the `switch` folder of `CarlNX-Mods_v*.zip` to the SD card.
4. Hold **`R`** while you start any installed game, then choose **CarlNX (mods)**. This is Title Takeover. Don't start it from the Album (Applet Mode), which doesn't have enough memory.

`sdmc:/switch/CarlNX/user/asi_loader.log` says what was loaded, and why something wasn't.

## CarlNX versions

**Use CarlNX v1.0.0.** v0.8.0 and v0.8.1 also work. [`checked.json`](checked.json) lists the versions we checked, and the Mod Manager reads the newest list.

**Updating CarlNX:** replace `gta_sa.nro` and `gta_sa.elf.symbols.txt` together. Your mods stay as they are. A version that isn't on the list may work too, but back up your saves first. A CarlNX release without `gta_sa.elf.symbols.txt`, such as v0.9.0 RC, can't load mods.

To find out whether a CLEO script can work, run `python3 tools/check-cs.py <script.cs>` on a PC.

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

That finds a function that is gone, but not a structure whose layout changed: see [a new CarlNX version](#a-new-carlnx-version).

All three build in the `devkitpro/devkita64` container on Linux, and on Windows in devkitPro's MSYS2 shell. On Windows, write `CARLNX` as `/c/full/path/to/CarlNX`, with no spaces in it. `make -j8` is faster.
[`docs/README.md`](docs/README.md) has the container tools.

### Package

```sh
python3 tools/make-package.py 1.0.0 /path/to/gta_sa.elf.symbols.txt ...      # on Windows: py -3 tools/make-package.py ...
```

This makes `build/CarlNX-Mods_v1.0.0.zip` from the three `dist/` folders, if every symbols file given has all the names the plugins need. Give those of
all the versions in `checked.json`. CarlNX's PC installer v0.8.1 only takes the older kind of package, which was bound to one `gta_sa.nro`.

### A new CarlNX version

It needs no new release here if nothing changed that the plugins use. From the source of the released package (its tag), on Linux with podman:

```sh
tools/check-carlnx.sh /path/to/CarlNX v1.0.0 CarlNX-Mods_v1.0.0.zip
```

It builds the plugins with that version's headers. When they come out the same byte for byte, and the release has every name they need, it prints a line for
`checked.json`: add it by a pull request. Otherwise it says what differs, and a new release may be needed. `mods` in that file is the oldest CarlNX-Mods
that the CarlNX version can use.

### Release

1. Write the text in `docs/releases/v1.0.0.md` and get it into `main`. The checksums are added by themselves.
2. Try the builds: `gh workflow run release.yml`, or the button in GitHub's Actions tab. This makes no release.
3. Tag it: `git tag v1.0.0 origin/main && git push origin v1.0.0`. GitHub then makes a **draft** with the package and the Mod Manager for Windows and Linux.
4. Download the draft's files, try them on a Switch, and publish it.

### Tests

- `make test` in Mod Loader and CLEO needs the PC's `g++`.
- `python3 manager/test_mods.py` needs nothing else.
- `make test` in the ASI loader needs `aarch64-linux-gnu-gcc` and `qemu-aarch64`.

## Tested

- **CarlNX v1.0.0**: in the Citron emulator, with the released `gta_sa.nro`. Not on a real Switch yet.
- **CarlNX v0.8.0**, built from its tag: on a real Switch (V2, handheld, Atmosphère 1.12.2, HOS 23.0.1) and in Citron.
- **Not tested:** docked mode, other controllers, sessions of several hours, and most mods.

CLEO runs RZL-Trainer 5.0.1 on that Switch, unchanged, also with the
[files a script can't change](Carlnx-CLEO5/carlnx/README.md#files-a-script-cant-change).

## Credits

- **[FuraHan](https://github.com/FuraHan)**: author of the ASI loader, Mod Loader and CLEO for CarlNX
- **[Holymagi](https://github.com/Holymagi)**: CarlNX, and this repository

They follow these projects for PC:

- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) by ThirteenAG
- [Mod Loader](https://github.com/thelink2012/modloader) by LINK/2012
- [CLEO](https://github.com/cleolibrary/CLEO5) by Seemann, Alien, Deji and Miran

The logo is CarlNX's own, with "MODS" added in the [Chomsky](https://github.com/ctrlcctrlv/chomsky) font by Fredrick Brennan (OFL).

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
