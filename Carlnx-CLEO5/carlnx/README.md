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

A section with a script's file name, such as `[RZL-Trainer.cs]`, has the keys of that script only, in place of `[Keys]`.
Leave out the keys for a script that reads the gamepad by itself, or a button does two things at once. `PAD = REAL` there gives
that script the console's own L, R, D-pad, L3, R3, + and - for L1, R1 and so on. Without it a script gets them by what they do
in the game: R1 is the button to aim on foot (ZL, in CarlNX's usual layout) and the handbrake in a car (A).

A mod can bring its keys in a file of its own, `cleo/keys/<any name>.ini`, written the same way. `cleo/keys.ini` is read last, so what you
set there wins. [The Mod Manager](../../manager/README.md) writes these files.

## RZL-Trainer 5.0.1

Copy `RZL-Trainer.cs` to `cleo/` as it is. The first start writes its files: the game stands still for about 6 seconds, only
that once. The first time the menu opens it shows a
tutorial and asks for a language and shortcuts. If `cleo/keys.ini` is
from before, add this to it:

```ini
[RZL-Trainer.cs]
PAD = REAL
```

| Buttons | |
|---|---|
| R + D-pad left | open, close |
| D-pad up, down; L + up, down | move; a page |
| D-pad right; left | choose; back |
| L + D-pad left, right | change a value |

Its sounds and music are silent. These do nothing: overturned cars that don't burn, the jetpack's height limit, trains that
don't derail, the frame limiter's wait, a vehicle's moving parts, and what needs the plugins CLEO+ or NewOpcodes. It can't
add skins in `modloader/RZL-Skin/`, as [scripts can't write there](#files-a-script-cant-change).

## What works

All commands of the game, and CLEO 5's own: scripts and custom missions, script functions and modules, saved scripts,
math, memory, files, `.ini` files, texts, drawing, vehicles and people nearby, keys, and the debug commands. Each script
has its own texts, boxes and pictures on the screen.

`python3 tools/check-cs.py <script.cs>`, from the top folder, says on a PC what in a script this port can't do.

## What can't work

A script that does one of these stops with a line in the log; the game and the other scripts go on.

- **Memory addresses of the PC game** (`0A8D: 0xB6F5F0 ...`), calls to its code (`0AA5` to `0AA8`) and **fields of a car, a
  person or an object by its address** (`0A97` and then `0A8D`), except the ones in `src/pc.cpp`: this is another program,
  with nothing at those addresses. The file has a table of those that scripts here have needed (of version 1.0 US), and
  more can be added.
- CLEO plugins made for Windows (`.cleo`).

These go on without an effect: `0AA2` finds no DLL, sound streams (`0AAC` and the others of the Audio plugin) are silent, and
a change to the PC game's code is only noted in the log, if it isn't one that `pc.cpp` does in another way.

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
- `pc.cpp`: what scripts expect of the PC game's memory and code.
- What scripts write waits in memory until the end of the frame, or until a command looks at files (`files_sync`): each write to
  a real SD card takes milliseconds, and scripts write files byte by byte.
- `engine.cpp`: hooks the game's script functions and runs each command. `core`, `data`, `files`, `screen` and `game`
  have the commands.
- Nothing here calls the graphics library: texts and pictures are drawn by the game's own functions.

## Build

Needs `Carlnx-Ultimate-ASI-Loader` next to this folder, and a CarlNX checkout there too or in `CARLNX=<its path>`. `make` (devkitPro) gives `dist/`; `make test` runs
the unit tests with the PC's `g++`. `tests/setup.sh <game folder>` puts scripts there that try the commands; after a run
`cleo/result.txt` must be the same as `tests/expected.txt`.

Works on a real Switch (V2, handheld, Atmosphère 1.12.2, HOS 23.0.1) and in the Citron emulator.
