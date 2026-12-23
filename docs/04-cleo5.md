# 04 — CLEO5 Audit & `cleo5-nx` Design

> From before the code was written. Names such as `cleo5-nx`, `modloader-nx` and `mods.log` were plans: what was made is in
> [05-architecture.md](05-architecture.md) and in the README of each folder.

## Upstream Codebase Audit
From `CLEO5/source/`:
- **Only 20 Game Memory Hooks** (`CGameVersionManager.cpp` `MA_*` enum):
  - `MA_CALL_GAME_PROCESS`, `MA_CALL_CTEXTURE_DRAW_BG_RECT`
  - `MA_SCM_BLOCK_REF`, `MA_MISSION_BLOCK_REF`
  - `MA_CALL_INIT_SCM1`, `MA_CALL_INIT_SCM2`, `MA_CALL_INIT_SCM3`
  - `MA_CALL_SAVE_SCM_DATA`, `MA_CALL_PROCESS_SCRIPT`
  - `MA_CALL_DRAW_SCRIPT_TEXTS_BEFORE_FADE`, `MA_CALL_DRAW_SCRIPT_TEXTS_AFTER_FADE`
  - `MA_CALL_GAME_SHUTDOWN`, `MA_CALL_GAME_RESTART_1/2/3`
  - `MA_CALL_DEBUG_DISPLAY_TEXT_BUFFER_IDLE`, `MA_CALL_DEBUG_DISPLAY_TEXT_BUFFER_FRONTEND`
  - `MA_OPCODE_HANDLER_REF_1`, `MA_OPCODE_HANDLER_REF_2`
  - `MA_CALL_CREATE_MAIN_WINDOW`
  *(Compared to ModLoader's 373 sites, CLEO5's core hook surface is remarkably small and clean!)*

- **Hard x86 / Win32 Blockers in `CLEO5/source/`:**
  1. `CCodeInjector.h:38`: `VALIDATE_SIZE(memory_pointer, 4);` — fails on 64-bit AArch64 (`LP64`).
  2. `Mem.h:3-65`: Emits raw x86 opcodes (`0x90`, `0xE8` rel32 CALL, `0xE9` rel32 JMP) and casts pointers to `DWORD` (truncates 64-bit addresses).
  3. `CDmaFix.cpp`: Writes raw x86 machine bytes (`0x0824448B`) to hardcoded PC addresses (`0x463CC5`, etc.) — **delete** for CarlNX (unnecessary on native compiled C++).
  4. `CGameVersionManager.cpp`: Only recognizes 5 PC Windows exes (`GV_US10`, `GV_US11`, `GV_EU10`, `GV_EU11`, `GV_STEAM`) via magic bytes at `0x8A6168`/`0x8A4004`/`0x913000`. Replace with `GV_CARLNX_SWITCH` verified via `gta_sa.symbols.txt` hash.
  5. `CCustomOpcodeSystem.cpp:31` & `CScriptEngine.cpp:8`: Uses x86 `__fastcall (CRunningScript*, int dummy, WORD)` calling convention. Convert to plain AArch64 C ABI.
  6. `CPluginSystem.cpp:83-99`: Uses Windows `LoadLibrary` and preloads `bass.dll`. Replace with static plugin registration (or AArch64 module loader).
  7. `CCustomScript.cpp:184`: `memset(this, 0, sizeof(CRunningScript));` — **ABI critical**: CarlNX's `CRunningScript` (`src/Game/Control/script.h:350`) has 8-byte pointers (`pNext`, `pPrevious`, `BaseAddressOfThisScript`, `PCPointer`, `PCStack[]`).
  8. `CLEO5/third-party/plugin-sdk/` is an empty (uninitialized) submodule in this clone and targets x86 Windows only.

## All 9 Upstream `cleo_plugins/` Audit
| Plugin | Registered Opcodes | Key Dependencies | Switch Port Effort | Strategy |
| :--- | :---: | :--- | :---: | :--- |
| `Math` | 112 | Pure C++ math | **Low** | Direct port |
| `IniFiles` | 54 | `simpleini` (portable) | **Low** | Direct port |
| `DebugUtils` | 12 | Logging / screen text | **Low–Med** | Port script log; adapt `ScreenLog` to CarlNX HUD/font |
| `FileSystemOperations` | 147 | Win32 `FileUtils.cpp` | **Low–Med** | Swap `FileUtils.cpp` to POSIX (`stat`, `dirent`, `fopen`) |
| `GameEntities` | 62 | Game pools & entity structs | **Medium** | Bind to CarlNX pool symbols/headers |
| `Text` | 100 | `CText`, HUD drawing | **Medium** | Bind to CarlNX `CText`/font/draw hooks |
| `Input` | 44 | Win32 VK/mouse state | **Medium** | Map VK/gamepad checks to CarlNX `CPad` / Switch buttons |
| `Audio` | 85 | Windows `BASS.dll` | **High** | Replace `CSoundSystem`/`CAudioStream` with OpenAL Soft + `dr_mp3`/`libvorbis` |
| `MemoryOperations` | 124 | `LoadLibrary`, `VirtualProtect`, raw x86 calls | **Blocked (Safety Stub)** | Trap & log `0AA5`–`0AA8` DLL calls and unmapped PC `0x400000` reads/writes (`0A8C`/`0A8D`) |

*(Total: ~740 plugin opcodes across all 9 plugins.)*

## `.cs` Script Compatibility Reality
| Script Type | Will It Run on `cleo5-nx`? | Reason |
| :--- | :---: | :--- |
| Pure SCM + CLEO opcodes (`.cs`, `.cs3`, `.cs4`, `.cs5`) | **Yes** | GTA:SA SCM bytecode itself is architecture-independent |
| Uses `Math`, `IniFiles`, `FileSystemOperations`, `Text`, `GameEntities` | **Yes** (once plugins ported) | Implemented natively in AArch64 |
| Uses `Audio` opcodes (`0AAC`+) | **After Wave 3** | Requires OpenAL Soft / `dr_mp3` replacement for `BASS.dll` |
| Uses `Input` key checks | **With mapping** | Keyboard VK codes must map to Switch buttons (or optional USB keyboard) |
| Uses raw PC addresses (`0A8C`/`0A8D` poking `0x400000`–`0xCFFFFF`) | **No (Blocked/Logged)** | Addresses and struct layouts differ completely on AArch64 PIE |
| Uses `0AA5`–`0AA8` (`CALL_FUNCTION` / `LOAD_LIBRARY`) | **No (Blocked/Logged)** | Cannot execute x86 machine code or Windows DLLs |

## `cleo5-nx` Design Notes
- Reuse `OpcodeInfoDatabase`, `ScmFunction`, `CConfigManager`, `crc32`, `simpleini`, `simdjson`, and pure-logic opcode handlers.
- Enforce **safe trap/logging** for incompatible x86/PC-memory opcodes by default so bad scripts log a clear diagnostic to `sdmc:/switch/CarlNX/user/mods.log` instead of crashing the Switch.
- Optional future extension: an **opt-in PC-address-to-CarlNX compatibility table** for a handful of popular global variables (e.g., player/camera/weather flags) commonly poked by classic scripts.
