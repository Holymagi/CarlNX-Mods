# Ultimate ASI Loader for CarlNX

Drop an `.asi` next to the game and play, as on PC, with [CarlNX](https://github.com/Holymagi/CarlNX) on Switch.
CarlNX itself is not changed: its own tile still starts the game without mods.

## Install

1. Copy `CarlNX-ASI.nro` to `sdmc:/switch/CarlNX-ASI/`.
2. `gta_sa.elf.symbols.txt` must be next to `gta_sa.nro`, from **the same CarlNX build**. CarlNX's build makes it.
3. Put mods in `sdmc:/switch/CarlNX/`, and start **CarlNX (mods)** from the homebrew menu.

For an icon on the HOME menu, make a forwarder of `CarlNX-ASI.nro` (in Sphaira: the file's options, *Install Forwarder*).
It starts whatever is at that path, so a newer `CarlNX-ASI.nro` needs no new forwarder.

| Where | What |
|---|---|
| `*.asi`, `scripts/*.asi`, `plugins/*.asi` | plugins, built for CarlNX. A Windows `.asi` can't run: the log says so, and the game starts without it |
| `update/` | files that replace the game's, by the same path: `update/models/hud.txd` for `models/hud.txd` |
| `global.ini` | optional: `LoadPlugins`, `LoadFromScriptsOnly`, `OverloadFromFolder`, as in Ultimate ASI Loader |
| `user/asi_loader.log` | what was loaded, and why something wasn't |

With a missing or wrong symbols file the game starts without mods, and the log has the reason.

## A more detailed log (optional)

Put `log.asi` next to `gta_sa.nro`, and `user/carlnx.log` also gets the lines below. Delete the file to turn it off.
`make log` builds it.

| Line | When | Has |
|---|---|---|
| `[Play]` | each 10 s of play | frame rate, worst frame, memory for models, how full the game's pools are |
| `[Slow]` | a frame of 100 ms or longer | the time for shaders and textures, SD card reads, where the player was. At most 8 in 10 s |
| `[Event]` | as it happens | missions, interiors, vehicles, wanted level, deaths, arrests, saves, loads |
| `[Freeze]` | after 5 s without a sign of the main thread | the last known state, and a second line if the game goes on |

A crash report in `carlnx.log` then has the player's last states among its breadcrumbs. CarlNX's own `[LongFrame]` lines
come all the time, not only with the frame rate shown. Nothing the player types is logged.

## Write a plugin

An `.asi` is an ARM64 shared library with `InitializeASI()`. It uses the game's functions and variables by their names;
the loader connects them with the symbols file, so there are no addresses to update for a new CarlNX version.

    #include "carlnx_asi.h"
    static void (*original)();
    static void Process() { original(); /* once each frame */ }
    extern "C" void InitializeASI() { asi_hook(asi_sym("_ZN5CGame7ProcessEv"), (void *)Process, (void **)&original); }

- `example/` is a complete one. `sdk/carlnx_asi.h` has the functions, `sdk/asi.mk` the build rules.
- To use the game's own classes, include CarlNX's headers with the flags `$(GAME)` of `asi.mk` (see `tests/autoplay.*`).
  Such a plugin falls under CarlNX's GPL-3.0-or-later.
- `asi_menu_text()` puts your plugin's name and version at the bottom left of the menu, where CLEO has its own on PC.
- `sdk/check-asi.py plugin.asi gta_sa.elf.symbols.txt` lists names that the game doesn't have.
- Leave OpenGL alone where you can: a later CarlNX may draw with something else. `asi_sym()` returns NULL for a missing
  function, so a plugin can check first.

## Build

`make` (devkitPro: devkitA64, libnx) gives `dist/`. `make test` runs the unit tests with `aarch64-linux-gnu-gcc` and
`qemu-aarch64`; `make linux` builds the same loader for CarlNX's Linux version.

## How it works

The loader does hbloader's job once more: it maps the untouched `gta_sa.nro` and the plugins into memory, connects them,
runs each `InitializeASI()` at the start of the game's `main`, and lets the game go on.

Works on a real Switch (V2, handheld, Atmosphère 1.12.2, HOS 23.0.1) and in the Citron emulator. The PC test host has the Switch
kernel's memory rules, which Citron doesn't: test there first.
