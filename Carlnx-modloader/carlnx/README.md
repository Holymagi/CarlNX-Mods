# Mod Loader for CarlNX

Drop mods in `modloader/` and play, as on PC, with [CarlNX](https://github.com/Holymagi/CarlNX) on Switch. The game's
own files are never changed: take a folder out and that mod is gone.

## Install

1. Install the ASI loader for CarlNX (`Carlnx-Ultimate-ASI-Loader`).
2. Copy `modloader.asi` and `modloader/` next to `gta_sa.nro` in `sdmc:/switch/CarlNX/`.
3. Give each mod a folder of its own: `modloader/My car/infernus.dff`, `modloader/My car/infernus.txd`.

| What | How it's used |
|---|---|
| `.dff` `.txd` `.col` `.ifp`, binary `.ipl`, `carrec*.rrr`, and everything in a folder named `*.img` | in place of what `gta3.img` has |
| `.img` | each file in it, the same way. `player.img`, `cuts.img` and `anim.img` replace the game's whole |
| `handling.cfg` `vehicles.ide` `peds.ide` `carcols.dat` `carmods.dat` `weapon.dat` `gta.dat` | merged: several mods can each change other lines |
| lines for those files in a `.txt` | put in, when they are about something the game has |
| other files the game has (`hud.txd`, `main.scm`, `american.gxt`, `data/maps/...`) | in place of the game's |
| `.fxt` | texts, a key and its text on each line |

`modloader/modloader.ini` works as in Mod Loader: `Priority` (1 to 100, the highest wins, 0 is off), `IgnoreFiles`,
`IgnoreMods`, `ExcludeAllMods`, `IncludeMods`, `ExclusiveMods`, `Parents` and `Profile`. The log is
`user/asi_loader.log`. `modloader/.data/` is made again at each start.

## Not here

- `.asi` files and scripts inside `modloader/`: put them next to the game, and in `cleo/`.
- Clothes in a `player.img` folder, sound banks and radio tracks, `.profiles/`, `UseIfModule`.
- Changes while the game runs, and the in-game menu.
- One difference from PC: a car or weapon that a mod's data file leaves out stays as the game has it.

## Build

Needs `Carlnx-Ultimate-ASI-Loader` next to this folder. `make` (devkitPro) gives `dist/`; `make test` runs the unit
tests with the PC's `g++`.

Works on a real Switch (V2, handheld, Atmosphère 1.12.2, HOS 23.0.1) and in the Citron emulator.
