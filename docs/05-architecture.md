# 05: How it works

```
sdmc:/switch/CarlNX/                     the official install, unchanged
  gta_sa.nro
  gta_sa.elf.symbols.txt                 where the game's functions are: from the same build as gta_sa.nro
  modloader.asi   cleo.asi               plugins; also in scripts/ and plugins/
  modloader/<mod>/   cleo/*.cs   update/
sdmc:/switch/CarlNX-ASI/CarlNX-ASI.nro   the ASI loader, with its own icon in the launcher
```

The game's own icon still starts it without mods. Deleting a plugin removes it.

## The loader

1. `CarlNX-ASI.nro` reads `gta_sa.nro` into memory and maps it as the homebrew loader would, with a small pool for hooks
   and the plugins right behind it. No file of the game changes.
2. An `.asi` is an ARM64 ELF shared library with the PC's entry point, `InitializeASI()`. Windows `.asi` files are
   recognised and refused with a line in the log.
3. Plugins call the game's functions by their C++ names. The loader finds them in the symbols file, so there are no fixed
   addresses, and a new CarlNX needs its new symbols file rather than new plugins, as long as the functions and
   structures a plugin uses are still the same.
4. It hooks the game's `main`, starts each plugin there, and lets the game go on.

A symbols file from another build is refused: the game then starts without mods and the log says why. The log is
`user/asi_loader.log`.

**Releases need the symbols file.** CarlNX's build makes it. v1.0.0, v0.8.1 and v0.8.0 have it. v0.9.0 RC has only the `.nro`, so it can't load mods.

## If CarlNX's renderer changes (Mesa to deko3d)

Nothing here calls or hooks OpenGL, EGL, Mesa or deko3d; `check-asi.py --ours` fails a build that does. Mod Loader hands
over a mod's files in the game's formats, and CLEO draws through the game's text and sprite functions, all above the
renderer. A new one should need only the new symbols file. A plugin by someone else that does use OpenGL is skipped, with
the missing name in the log.

## Tested

- Unit tests for each of the three.
- The game without a window (ARM64 Linux, no renderer), with the user's own game files.
- The Switch build in Citron, all three together.
- The loader through a console's own `hbl.nsp` in Citron.
- A real Switch: all three together, in play.
