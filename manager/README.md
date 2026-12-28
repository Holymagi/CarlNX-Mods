# CarlNX Mod Manager

Choose a mod for the PC game as you downloaded it: this puts it where CarlNX's mods tools look for it, and gives its keys buttons. The
mod's own files are copied as they are, never changed. English and Indonesian.

## Use

1. **Choose your SD card.** With DBI or another MTP connection there is no drive to choose: take an empty folder on the PC, and copy
   what is in it to the card afterwards.
2. **Install the mods tools**, once and after an update of them. CarlNX itself must be there already.
3. **Add a mod**: a `.zip`, `.7z`, `.rar` or `.cs` file, or a folder. On Windows you can also drop it on the program's icon. It shows what goes where,
   whether each script can work, and which buttons its keys get. Change them if you like, then install.
4. Start **CarlNX (mods)**.

“My mods” turns a mod on and off, sets its priority and its buttons, and removes it. “Last log” says what went wrong in the last start.

| In the mod | Goes to |
|---|---|
| scripts (`.cs` `.cs3` `.cs4`), and all of a `cleo` folder | `cleo/` |
| `.fxt` texts next to a script | `cleo/cleo_text/` |
| a file that a script asks for by its path | that path, in `cleo/` or `modloader/` |
| models, textures, data files and the rest | `modloader/<the mod>/` |
| Windows programs (`.asi` `.dll` `.cleo` `.exe`) | left out: they can't run on the Switch |

## Good to know

- **“Should work” is about a script's commands**, as `tools/check-cs.py` reads them. Only playing it shows the rest. The list of commands is downloaded
  the first time; with no connection, scripts are “not checked” and their keys aren't found.
- **“can change your story progress”**: the script writes variables that the game's own missions use, often because Sanny Builder gave its names the same
  numbers. It may do no harm, or keep a mission from starting, and the save keeps that. Only the mod's author can mend it.
- **Keys that a script takes from its settings** can't be seen from outside. After playing, “Last log” names them: add them to `cleo/keys.ini`.
- **What can't work** is in the READMEs of [CLEO](../Carlnx-CLEO5/carlnx/README.md) and [Mod Loader](../Carlnx-modloader/carlnx/README.md): scripts' own sounds,
  Windows plugins, clothes and sound banks, for example.
- Files that are already there are never replaced without asking, and what was replaced comes back when the mod is removed. A file that changed
  since the install, such as a script's settings, stays.
- Keep to the mod author's terms: this program copies a mod for you to play, and gives you no right to share it.

What it installed is noted in `modloader/.installed/`, and each mod's buttons are in `cleo/keys/`.

## From source

Python 3.9 or later with tkinter. On Linux `.7z` and `.rar` need `bsdtar` or `7z`.

```sh
python3 -m pip install -r manager/requirements.txt
python3 manager/app.py
python3 manager/test_mods.py     # the tests, which need no window
```

customtkinter, which draws the window, puts its three fonts in `~/.fonts` on Linux. `manager/build.py` makes the program for the system it runs on.
