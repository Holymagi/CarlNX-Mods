# Documents and tools

[05-architecture.md](05-architecture.md) says how the ASI loader, Mod Loader and CLEO work together. 01 to 04 are the
investigation from before they were written; where they differ, 05 and the README of each folder are right.

1. [01-carlnx-surface.md](01-carlnx-surface.md): CarlNX's Switch build, paths, symbols and script structures
2. [02-ultimate-asi-loader.md](02-ultimate-asi-loader.md): what the PC loader does
3. [03-modloader.md](03-modloader.md): what the PC Mod Loader does, plugin by plugin
4. [04-cleo5.md](04-cleo5.md): CLEO 5's hooks, commands and plugins

Written after CLEO5 `a5477702`, Ultimate-ASI-Loader `9870df87` and modloader `c44a5bdb`. Their sources aren't in this
repository. Tested with CarlNX v0.8.0 (`3d144963`), v0.8.1 (`9c8c356b`) and v1.0.0 (`a4ff2eaf`).

## Tools

For Linux with podman. They expect a CarlNX checkout named `CarlNX` in the top folder, which git ignores, and never write to
it: the builds go in `build/`.

| Tool | Does |
| :--- | :--- |
| `tools/build-carlnx.sh switch\|arm64` | builds CarlNX in a container, outside its folder |
| `tools/check-carlnx.sh <CarlNX repository> <tag> <package>` | whether a released package can run on that CarlNX release |
| `CARLNX=<folder>` in front of `build-carlnx.sh` or `in.sh` | takes another CarlNX checkout than `CarlNX/`, such as a release's tag |
| `tools/in.sh switch\|arm64 <folder> <command>` | runs a build in a container: `tools/in.sh switch Carlnx-CLEO5/carlnx make` |
| `tools/run-headless.sh [frames]` | a new game on the PC with no window, with the plugins in `build/testdata` |
| `tools/run-citron.sh <nro> <seconds> [picture]` | the same in the Citron emulator, with a picture |
| `tools/where.py <log>` | the functions in a crash |
| `tools/check-cs.py <script.cs>` | what in a CLEO script this port can't do. Needs only Python; `tools/test_check_cs.py` tests it |
| `tools/story-vars.py <main.scm>` | makes `tools/story_vars.json` for it: the numbers of the variables that the game's own scripts share |
