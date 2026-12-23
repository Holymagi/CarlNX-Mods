# 03 — ModLoader Audit & `modloader-nx` Design

> From before the code was written. Names such as `cleo5-nx`, `modloader-nx` and `mods.log` were plans: what was made is in
> [05-architecture.md](05-architecture.md) and in the README of each folder.

## Why ModLoader Is the #1 Priority
Most GTA:SA mods are pure asset, texture, model, audio, text, or data-file mods distributed for `modloader/<mod_name>/`. Supporting `modloader/` delivers the biggest win for CarlNX users — **zero corruption of original `models/gta3.img` or `data/*.dat`**, instant install/uninstall by copying or deleting a folder.

## Upstream Codebase Audit
From `modloader/src/`:
- **Core (`src/core/`):**
  - `config.cpp`, `folder.cpp`, `modinfo.cpp`, `profiles.cpp`, `wildcard.cpp`, `logging.cpp`, `shared.cpp` — largely portable C++ logic for scanning `modloader/`, applying `modloader.ini` priorities, profiles, and ignore wildcards.
  - `plugins.cpp` — Windows `LoadLibrary` DLL loader checking `GetLoaderVersion`. Must be replaced by static plugin registry / `ual-nx` host API.
  - `watcher.cpp` — Hot-reload thread using Win32 `ReadDirectoryChangesW`, `OVERLAPPED`, `CreateEventA`, `CRITICAL_SECTION`. **Drop on Switch** (no practical runtime SD hot-swapping).
  - `exception.cpp`, `extras/gta3/menu.cpp` (`MenuExtender`) — Windows/x86 PC menu hooks (drop initially; optional future CarlNX menu integration).

- **All 11 Upstream GTA3/SA Plugins (`src/plugins/gta3/`):**
  Every single plugin references Win32 / `injector` / hardcoded x86 addresses (69 files total):
  | Plugin | Files w/ Win32 or x86 refs | Purpose | Switch Priority |
  | :--- | :---: | :--- | :--- |
  | `std.stream` | 8 | Overrides `.dff`/`.txd`/`.col`/`.ifp` inside `gta3.img` & CD streams | **Phase 1 (Critical)** |
  | `std.fx` | 1 | Overrides `loadscs.txd`, `effectsPC.txd`, `effects.fxp`, `hud.txd`, `fonts.txd`, `fronten*.txd` | **Phase 1 (Critical)** |
  | `std.sprites` | 1 | Script sprite TXD overrides | **Phase 1** |
  | `std.text` | 1 | Overrides `.gxt` and loads `.fxt` text additions | **Phase 1** |
  | `std.data` | 43 | Merges `handling.cfg`, `vehicles.ide`, `peds.ide`, `carcols.dat`, `carmods.dat`, `gta.dat`, `weapon.dat`, `timecyc.dat`, IPL/IDE | **Phase 2 (High Value)** |
  | `std.scm` | 1 | Overrides `main.scm` / script archives | **Phase 2** |
  | `std.movies` | 1 | Overrides intro movies (`Logo.mpg`, `GTAtitles.mpg`) | Phase 3 (Note: check CarlNX movie backend `pl_mpeg` vs `movie_null`) |
  | `std.bank` | 3 | Overrides audio bank entries | Phase 3 |
  | `std.tracks` | 1 | Overrides radio/audio tracks | Phase 3 |
  | `std.dmaudio` | 1 | Legacy DMAudio (GTA3/VC — **skip** for SA) | Skip |
  | `std.asi` | 8 | Loads `.asi` DLLs + x86 arg translators (`translator_cdecl.hpp`, `Bass.hpp`, `RyosukeSetModule.hpp`) | **Replaced by `ual-nx`** |

- **SA 1.0US Hook Map Breakdown (`modloader/src/translator/gta3/sa/10us.hpp`):**
  Total: **373 hardcoded x86 addresses**:
  - `Core`: 5 (`WinMain`, `Idle`, `FrontendIdle`, `gGameState`, `RwInitialized`)
  - `std.fx`: 21
  - `std.text`: 8
  - `std.movies`: 2
  - `std.scm`: 2
  - `std.sprites`: 1
  - `std.asi`: 2
  - `std.stream`: 55 + 7 (clothing) + 4 (non-streamed) + 8 (COLFILE fix) + 1 (other SA fix) = **75**
  - `std.bank`: 15
  - `std.data`: 77 + 39 (refreshing IDEs) = **116**
  - `std.tracks`: 8
  - `traits`: 8
  - `MenuExtender` + `aScreens`: 19 + 91 = **110** (optional — skip for v1)

  Excluding `MenuExtender` (110) and `std.asi` (2), the actual SA core hook surface is **~260 PC sites**, most of which collapse down to **~10–15 high-level function hooks** on CarlNX (`ResolvePath`, `CFileMgr::OpenFile`, `CdStreamOpen`, `CTxdStore::LoadTxd`, `CText::Load`, etc.) because we have full symbol names via `gta_sa.symbols.txt` instead of mid-function x86 call-site patches!

## Key Portability Advantage: Upstream `src/shared/`
- `modloader/src/shared/datalib/` — pure template C++ data parser/serializer framework (worth evaluating for reuse in `std.data`).
- `modloader/src/shared/fxt_parser/` — portable FXT text file parser.
- `modloader/src/shared/ini_parser/` — portable INI parser.
- `modloader/src/shared/f92la/` — Fastman92 Limit Adjuster interop (skip unless needed).

## `modloader-nx` Phased Design
1. **Core Indexer (Host-Testable First):**
   - Recursively scan `sdmc:/switch/CarlNX/modloader/<mod>/`.
   - Apply `modloader.ini` priority, profiles, disabled mods, and ignore wildcards.
   - Normalize paths (`\` ↔ `/`, case-insensitive match — critical on Switch FAT32/exFAT + Linux host tests).
   - Map every virtual path (`models/txd/loadscs.txd`, `data/carcols.dat`, loose `male01.dff`/`male01.txd` for `gta3.img`) to the highest-priority mod file on SD card.
2. **Stage A — Loose File / TXD / Text / SCM Redirection:**
   - Hook `ResolvePath` + `CFileMgr::OpenFile` (covers `std.fx`, `std.text` GXT, `std.scm`, `std.movies`, and whole-file `data/*.dat` replacements immediately).
   - Hook `CTxdStore::LoadTxd` & `CText::Get`/`Load` (for `.fxt` additions).
3. **Stage B — IMG / Stream Overrides (`std.stream`):**
   - Hook `CdStreamOpen` and streaming directory registration (`CDirectory` / `CStreamingInfo`) so loose `.dff`/`.txd`/`.col`/`.ifp` inside `modloader/<mod>/` override packed `gta3.img` entries without repacking.
4. **Stage C — Partial Data Merging (`std.data`):**
   - Merge conflicting mod edits to `handling.cfg`, `vehicles.ide`, `peds.ide`, `carcols.dat`, `carmods.dat`, `gta.dat`, `weapon.dat`, `timecyc.dat` (starting with the most commonly modded files).
5. **No-Runtime Alternative (Pre-Launch Overlay Mode):**
   - For users without SaltyNX/mod-enabled side-client, the exact same **Core Indexer** can power a pre-launch `.nro` that backs up touched vanilla files and applies/reverts `modloader/` overlays before chainloading `gta_sa.nro`.
