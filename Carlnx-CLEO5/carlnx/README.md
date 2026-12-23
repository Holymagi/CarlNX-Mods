# CLEO for CarlNX

Drop scripts in `cleo/` and play, as on PC, with [CarlNX](https://github.com/Holymagi/CarlNX) on Switch.

## Install

1. Install the ASI loader for CarlNX (`Carlnx-Ultimate-ASI-Loader`).
2. Copy `cleo.asi` and `cleo/` next to `gta_sa.nro` in `sdmc:/switch/CarlNX/`.
3. Put scripts in `cleo/`: `.cs`, and `.cs3` and `.cs4` for older ones. Their texts go in `cleo/cleo_text/` (`.fxt`),
   function files in `cleo/cleo_modules/`.

`user/asi_loader.log` has a line for each script that starts, and says why one stopped. Without a `cleo` folder the
plugin does nothing.

## Keys

Most scripts wait for a keyboard key, and the console has none. The first start writes `cleo/keys.ini`, which says which
buttons stand for which key. Hotkeys are yours to choose:

```ini
[Keys]
F5 = MINUS+UP
[Cheats]
HELLO = MINUS+DOWN
```

When a script asks for a key or a cheat word that isn't there, the log names it.

## What works

All commands of the game, and CLEO 5's own: scripts and custom missions, script functions and modules, saved scripts,
math, memory, files, `.ini` files, texts, drawing, vehicles and people nearby, keys, and the debug commands. Each script
has its own texts, boxes and pictures on the screen.

## What can't work

A script that does one of these stops with a line in the log; the game and the other scripts go on.

- **Memory addresses of the PC game** (`0A8D: 0xB6F5F0 ...`) and calls to its code (`0AA5` to `0AA8`): this is another
  program, with nothing at those addresses. Scripts can use memory they allocate, their own code and variables, and the
  game's `$` variables at the addresses they have on PC.
- **Fields of a car, a person or an object by its address** (`0A97` and then `0A8D`): `0A97` gives a value that only the
  commands taking such an address back accept.
- **DLL files** (`0AA2` to `0AA4`) and CLEO plugins made for Windows (`.cleo`).
- CLEO's sound streams (`0AAC` and the others of its Audio plugin).

## Files a script can't change

Scripts can read files in the game's folder (`sdmc:/switch/CarlNX/`) and write there, for example their own `.ini`. A script
that asks for a file outside of it stops. These can't be written, moved or deleted by a script: the command fails, the log
has a line, and the script goes on.

- `.asi`, `.nro`, `.elf` and `.symbols.txt` files, in any folder
- what is in `scripts/`, `plugins/`, `update/` (or the folder in `global.ini`), `modloader/`, `anim/`, `audio/`, `data/`,
  `models/`, `movies/`, `text/` and `cleo/cleo_saves/`
- `global.ini`, `carlnx_install.log`, and in `user/`: the saves (`GTASAsf*.b`), `settings.ini`, `gta_sa.set` and `alsoft.ini`
- names like `GTA_SA~1.NRO`, which can stand for another file

`src/sandbox.h` has the rules.

## Saves

Saves are `cleo/cleo_saves/cs<slot>.sav`, laid out as on PC.

## How it differs from CLEO's sources

[CLEO 5's own sources](https://github.com/cleolibrary/CLEO5) aren't in this repository, as they can't be compiled for this
console: they are built on x86 code, Windows, 32-bit pointers and C++ exceptions. The files here are written anew after what
those sources do (at commit `a5477702`). A fix made upstream has to be brought over by hand.

- `memory.h`: scripts see 32-bit addresses that are looked up here, and each use is checked.
- `engine.cpp`: hooks the game's script functions and runs each command. `core`, `data`, `files`, `screen` and `game`
  have the commands.
- Nothing here calls the graphics library: texts and pictures are drawn by the game's own functions.

## Build

Needs `Carlnx-Ultimate-ASI-Loader` next to this folder, and a CarlNX checkout there too or in `CARLNX=<its path>`. `make` (devkitPro) gives `dist/`; `make test` runs
the unit tests with the PC's `g++`. `tests/setup.sh <game folder>` puts scripts there that try the commands; after a run
`cleo/result.txt` must be the same as `tests/expected.txt`.

Works on a real Switch (V2, handheld, Atmosphère 1.12.2, HOS 23.0.1) and in the Citron emulator.
