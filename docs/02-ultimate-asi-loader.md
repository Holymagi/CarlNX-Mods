# 02 — Ultimate-ASI-Loader Audit & `ultimate-asi-loader-nx` Design

> From before the code was written. Names such as `cleo5-nx`, `modloader-nx` and `mods.log` were plans: what was made is in
> [05-architecture.md](05-architecture.md) and in the README of each folder.

## What Upstream `Ultimate-ASI-Loader` Does
From `Ultimate-ASI-Loader/readme.md` and `source/loader/`:
1. **DLL Proxy (`proxy/`):** Impersonates Windows system/game DLLs (`dinput8.dll`, `vorbisFile.dll`, `d3d9.dll`, `version.dll`, etc.) and forwards exports to `<name>Hooked.dll` (or built-in `vorbisfile`/`d3d8to9`).
2. **Startup Hook (`startup/`):** Delays plugin loading until game code starts (`DontLoadFromDllMain=1`, `LoadFromAPI`).
3. **Plugin Discovery & Loader (`plugins/`):** Scans root, `scripts/`, `plugins/`, and `update/` (recursively 1 level if `LoadRecursively=1`), loads `*.asi` via `LoadLibrary`, calls exported `InitializeASI()`.
4. **Configuration (`global.ini`):** Reads `[GlobalSets]` (`LoadPlugins`, `LoadFromScriptsOnly`, `LoadRecursively`, `LoadExtraPlugins`, `DebugLog`, etc.) and `[FileLoader]` (`OverloadFromFolder=update`).
5. **Virtual File System (`vfs/`):** Hooks ~30 Win32 file APIs (`CreateFile*`, `FindFirstFile*`, `GetFileAttributes*`, `ReadFile`, etc.) to serve files from `update/` and zip packages transparently.
6. **Extras (Windows-only):** Crash dumps (`crash/`), Windows Task Dialog UI (`ui/`), C++ runtime snippets (`cxx/`), compat wrappers (`d3d8`, `wndmode`, `xidi`, `xlive`).

## Why Upstream Cannot Compile or Run on Switch
- **No DLL proxy mechanism:** CarlNX statically links `vorbisfile`, `SDL2`, `EGL`, `openal`.
- **x86/x64 PE binary format:** Existing PC `.asi` plugins are Windows PE DLLs; AArch64 HorizonOS cannot execute them natively.
- **Win32 API coupling:** `source/loader/core/pe.cpp`, `core/hooks.cpp`, `vfs/hooks.cpp`, `plugins/plugins.cpp`, `crash/`, and `ui/` are 100% Win32-specific.

## What *Should* Be Adapted: `ultimate-asi-loader-nx` (Custom AArch64 ASI Replacer)
Think of `ultimate-asi-loader-nx` as replacing the **ASI loader role and user-facing folder contract** — not emulating Windows PE DLLs.

### User-Facing Folder Layout (Mirrors PC GTA:SA)
```text
sdmc:/switch/CarlNX/
├── global.ini              # [GlobalSets] LoadPlugins, LoadExtraPlugins, DebugLog, etc.
├── update/                 # [FileLoader] OverloadFromFolder override layer (highest priority)
├── scripts/                # Optional AArch64 plugins (e.g., future *.nxasi / registered modules)
├── plugins/                # Optional AArch64 plugins
├── modloader/              # Consumed by modloader-nx
└── cleo/                   # Consumed by cleo5-nx
```

### Reusable Semantics from `Ultimate-ASI-Loader/data/plugins/global.ini`
| Option | Supported in `ual-nx`? | Switch Behavior |
| :--- | :---: | :--- |
| `LoadPlugins` | Yes | `0` skips all plugin & VFS activation cleanly |
| `LoadFromScriptsOnly` | Yes | Controls whether root folder is scanned |
| `LoadRecursively` | Yes | Scans 1 level of subfolders in `scripts/`/`plugins/` |
| `LoadExtraPlugins` | Yes | Defaults to `modloader` loaded first (matching PC!) |
| `DebugLog` | Yes | Writes `sdmc:/switch/CarlNX/user/mods.log` |
| `OverloadFromFolder` | Yes | Highest-priority file override (default `update`) |
| `DontLoadFromDllMain` / `LoadFromAPI` | N/A | Replaced by explicit game-state hook (`GS_START_UP` / `GS_INIT_ONCE`) |
| `UseD3D8to9` / `ModernUI` / `CxxHotReload` | No | PC Windows-only |

### Plugin Contract (ASI Replacer API)
Instead of Windows `__declspec(dllexport) void InitializeASI()`, `ultimate-asi-loader-nx` defines a tiny C ABI plugin descriptor (`nx_plugin_api.h`):
- `uint32_t api_version`
- `const char *name`
- `const char *version`
- `int priority` (lower loads earlier; `modloader-nx` loads first)
- `int (*on_init)(const nx_host_api_t *host)` — receives symbol resolver, hook helper, VFS registration, logger, and game root path
- `void (*on_frame)(void)` — optional per-frame hook
- `void (*on_shutdown)(void)` — optional cleanup

This lets `modloader-nx` and `cleo5-nx` be built as **clean, decoupled plugins** plugged into `ultimate-asi-loader-nx` — either statically linked into the optional loader bundle (safest on HorizonOS `W^X`) or loaded dynamically if HorizonOS code-page mapping is enabled.

### Components Explicitly Dropped
- `source/compat/` (`d3d8`, `wndmode`, `xidi`, `xlive`, `vorbisfile`)
- `source/loader/proxy/` (PE export forwarding / thunks)
- `source/loader/ui/` (Windows TaskDialog / ModernUI)
- `source/loader/crash/` (CarlNX already has `switch_diag.c` crash reports)
- `source/loader/cxx/` (runtime C++ snippet JIT compiler — blocked by Switch `W^X` and unnecessary initially)
