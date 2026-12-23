# 01 — CarlNX Switch Runtime & Hook Surface

> From before the code was written. Names such as `cleo5-nx`, `modloader-nx` and `mods.log` were plans: what was made is in
> [05-architecture.md](05-architecture.md) and in the README of each folder.

## Build & Linking Model
From `CarlNX/port/linux/CMakeLists.txt`:
- Target: HorizonOS **AArch64 (`aarch64-none-elf`)**, `libnx`, `-fPIE`, `-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -ftls-model=local-exec`.
- Game & platform C++ units compile as **`-std=gnu++98 -fno-exceptions -fno-rtti`** (`gtasa_game` adds `-funsigned-char`).
- `gta_sa.nro` is a **single statically linked executable** produced by `elf2nro` (lines 709–764).
  - Statically linked libraries: `vorbisfile`, `vorbis`, `ogg`, `openal`, `SDL2`, `EGL`, `GLESv2`, `glapi`, `drm_nouveau`, `stdc++`, `pthread`, `nx`, `m`.
  - **Consequence:** There is no `vorbisFile.dll`, `dinput8.dll`, or any external shared library for a PC-style DLL proxy to hijack.

## Dynamic Loading & Win32 Shim Coverage
- **`dlopen` / `dlsym` / `dlclose`:** Explicitly stubbed out on Switch in `CarlNX/port/linux/platform/diagnostics.cpp:19-25`:
  ```cpp
  static inline void *dlopen(const char *, int) { return NULL; }
  static inline void *dlsym(void *, const char *) { return NULL; }
  static inline int dlclose(void *) { return 0; }
  static inline const char *dlerror(void) { return "dlopen not supported on Switch"; }
  ```
- **Win32 shim (`CarlNX/port/linux/platform/win32.cpp`):**
  - **Present:** File handles (`CreateFileA`, `FindFirstFileA`, etc.), detached pthreads (`CreateThread`), semaphores, case-insensitive `ResolvePath()`, `CoInitialize`/`CoUninitialize` no-ops.
  - **Missing:** `LoadLibrary*`, `GetProcAddress`, `FreeLibrary`, `GetModuleHandle*`, `VirtualProtect`, `VirtualAlloc`, `ReadDirectoryChangesW`.

## Hardcoded SD Paths (Key Enabler for Side-Client `.nro`)
From `CarlNX/port/linux/platform/paths.cpp`:
- Line 59–61:
  ```cpp
  #ifndef GTASA_SWITCH_ROOT
  #define GTASA_SWITCH_ROOT "sdmc:/switch/CarlNX"
  #endif
  ```
- `PortSelectDataDirectory()` resolution order:
  1. `--data <folder>` or `--data=<folder>`
  2. `GTASA_DATA` env var
  3. Default on Switch: `"sdmc:/switch/CarlNX"`
- `PortUserDirectory()` resolution order:
  1. `GTASA_USER_DIR` env var
  2. Default on Switch: `"sdmc:/switch/CarlNX/user"`
- **Implication:** Any `.nro` launched from a *different* folder (e.g. `sdmc:/switch/CarlNX-ModLoader/`) automatically resolves game data, saves, `settings.ini`, logs, and `User Tracks` to `sdmc:/switch/CarlNX/` with zero file duplication.

## Built-In Symbol Table Output (`gta_sa.symbols.txt`)
From `CarlNX/port/linux/CMakeLists.txt:704-708` and `CarlNX/tools/linksymbols.py`:
- Every non-macOS build (including Switch) automatically emits **`gta_sa.symbols.txt`** next to the `gta_sa` ELF.
- Format:
  ```text
  # gta_sa aarch64 ELF, base 0x0, PIE, sha256 ...
  <hex_addr> <mangled_symbol_name>[\t<demangled_name>]
  ```
- Because the Switch binary is PIE at link base `0x0`, runtime address resolution is simply:
  `runtime_addr = loaded_image_base + sym_addr`
- This makes **build-verified symbol hooking** far cleaner and safer than fragile x86 byte-pattern scanning.

## Existing HorizonOS / SaltyNX Support
From `CarlNX/port/linux/platform/switch_saltynx.c` & `CarlNX/docs/nro-to-nsp-forwarder.md`:
- `gta_sa.nro` already talks to **SaltyNX 0.7.0+** (`SaltySD` / `InjectServ`) to publish NX-FPS telemetry (`0x465053`, `API=2` EGL).
- Title Takeover (`hbmenu` / `Sphaira` with `R` held) gives full application memory (`applet_type=0`); Applet Mode is unsupported.
- NSP forwarders are user-built local shortcuts pointing to `/switch/CarlNX/gta_sa.nro` and provide a dedicated Title ID — which is also what SaltyNX plugins normally target.

## Key ABI Difference: `CRunningScript` (64-bit LP64 vs PC 32-bit ILP32)
From `CarlNX/src/Game/Control/script.h:350-374`:
- `pNext`, `pPrevious`, `BaseAddressOfThisScript`, `PCPointer`, and `PCStack[MAX_STACK_DEPTH]` are **8-byte pointers** on AArch64 (comments in the header still show legacy PC 32-bit offsets like `// 0x0`, `// 0x4`, `// 0x10` — do **not** trust those comments for AArch64 byte offsets!).
- Any AArch64 CLEO port **must** compute struct layout from `CarlNX`'s actual headers/ABI, not PC x86 offsets.

## Primary Hook Targets Available in CarlNX
| Target | Used By | Location in `CarlNX/` |
| :--- | :--- | :--- |
| `gGameState` | UAL, ModLoader, CLEO5 | `port/linux/platform/osw_linux.cpp:78` |
| `Idle()` / `FrontendIdle()` | ModLoader, CLEO5 | `src/Game/Core/Main.cpp` / `osw_linux.cpp` |
| `ResolvePath()` | UAL VFS, ModLoader | `port/linux/platform/win32.cpp` |
| `CFileMgr::OpenFile()` | UAL VFS, ModLoader (`std.data`, `std.scm`, `std.text`, `std.fx`) | `src/Game/Core/FileMgr.cpp` |
| `CdStreamOpen()` | ModLoader (`std.stream`, `std.bank`) | `port/linux/platform/cdstream_linux.cpp:206` |
| `CTxdStore::LoadTxd()` | ModLoader (`std.fx`, `std.sprites`) | `src/Game/Core/TxdStore.cpp` |
| `CTheScripts::Init()` / `Process()` | CLEO5 | `src/Game/Control/script*.cpp` |
| `CRunningScript::ProcessOneCommand()` | CLEO5 | `src/Game/Control/script*.cpp` |
| `CText::Load()` / `LoadMissionText()` | ModLoader (`std.text`), CLEO5 (`Text`) | `src/Game/Text/` |

## Host Build Environment Note
- This Linux workspace currently has `cmake`, `ninja`, and `python3`, **but does NOT have `devkitPro` / `aarch64-none-elf-gcc`** installed (`DEVKITPRO=unset`, `/opt/devkitpro` absent).
- Host-side unit tests and offline Python tools can run here immediately; Switch `.nro`/`.elf` compilation requires either Windows/MSYS2 `devkitPro` or installing `devkitPro` on Linux.
