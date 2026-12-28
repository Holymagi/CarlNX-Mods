"""Puts PC mods where CarlNX's mods tools look for them. A mod's own files are copied as they are, never changed: only
their folders are chosen here, and keys are added in a file next to them. app.py is the window for this.

Paths of the console are written from the game's folder (sdmc:/switch/CarlNX), with "/"."""
import hashlib
import importlib.util
import json
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import zipfile

import linux

ROOT = getattr(sys, "_MEIPASS", None) or os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RECORDS = "modloader/.installed"  # Mod Loader and CLEO skip names that start with a dot
OFF = "cleo/.off"
SCRIPTS = (".cs", ".cs3", ".cs4")
PROGRAMS = (".asi", ".dll", ".cleo", ".exe", ".bat", ".cmd", ".msi", ".nro", ".elf", ".nso", ".nsp", ".lua", ".luac", ".sf")
ARCHIVES = (".zip", ".rar", ".7z")
DOCUMENTS = (".md", ".url", ".htm", ".html", ".pdf", ".doc", ".docx", ".rtf", ".png", ".jpg", ".jpeg", ".gif", ".webp", ".mp4", ".lnk")
STREAMED = (".dff", ".txd", ".col", ".ifp")  # Mod Loader knows these by name alone, in any folder
GAME_FILES = STREAMED + (".img", ".ipl", ".ide", ".rrr", ".gxt", ".cfg", ".scm", ".fxt")
GAME_FOLDERS = ("anim", "audio", "data", "models", "movies", "text")
GAME_DATA = ("carcols.dat", "carmods.dat", "weapon.dat", "gta.dat", "default.dat", "timecyc.dat", "ped.dat", "pedstats.dat",
             "melee.dat", "object.dat", "surface.dat", "popcycle.dat", "water.dat", "procobj.dat", "plants.dat", "fonts.dat")
# Never a mod's to bring: the game's own folders, saves, and what the tools and the player keep
PROTECTED = tuple(one + "/" for one in GAME_FOLDERS + ("user", "update", "scripts", "plugins", "cleo/cleo_saves", "cleo/keys", OFF, RECORDS, "modloader/.data"))
PROTECTED_FILES = ("cleo/keys.ini", "modloader/modloader.ini", "global.ini", "stream.ini", "carlnx_install.log")


class ModError(Exception):
    """`key` is one of app.py's texts, `details` what goes in it"""

    def __init__(self, key, **details):
        super().__init__(key + "".join(" %s=%s" % one for one in details.items()))
        self.key, self.details = key, details


def sha256(path):
    digest = hashlib.sha256()
    with open(path, "rb") as file:
        for block in iter(lambda: file.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def extension(path):
    return os.path.splitext(path)[1].lower()


# ---- a mod as it was downloaded


def _unpack_zip(path, folder):
    with zipfile.ZipFile(path) as archive:
        for entry in archive.infolist():
            name = entry.filename.replace("\\", "/")
            if entry.flag_bits & 1:
                raise ModError("archive_password")
            if stat.S_ISLNK(entry.external_attr >> 16) or name.startswith("/") or ":" in name or ".." in name.split("/"):
                raise ModError("archive_unsafe", name=name)
            if re.search(r'[*?"<>|\x00-\x1f]', name):  # neither Windows nor an SD card can have it
                raise ModError("name_bad", name=name)
            target = os.path.join(folder, *[part for part in name.split("/") if part])
            if name.endswith("/"):
                os.makedirs(target, exist_ok=True)
                continue
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with archive.open(entry) as source, open(target, "wb") as file:
                shutil.copyfileobj(source, file, 1 << 20)


def _unpack_other(path, folder):
    """Windows 10 and later have bsdtar as "tar", which reads .7z and .rar. Linux's own tar doesn't"""
    commands = [["bsdtar", "-xf", path, "-C", folder], ["7z", "x", "-y", "-p", "-o" + folder, path], ["7zz", "x", "-y", "-p", "-o" + folder, path]]
    if os.name == "nt":
        system_tar = os.path.join(os.environ.get("SystemRoot", r"C:\Windows"), "System32", "tar.exe")
        commands = [[system_tar, "-xf", path, "-C", folder], ["7z", "x", "-y", "-p", "-o" + folder, path],
                    [r"C:\Program Files\7-Zip\7z.exe", "x", "-y", "-p", "-o" + folder, path]]
    tried = False
    for command in commands:
        program = shutil.which(command[0])
        if not program:
            continue
        tried = True
        hidden = {"creationflags": subprocess.CREATE_NO_WINDOW} if os.name == "nt" else {}
        if not subprocess.run([program] + command[1:], stdin=subprocess.DEVNULL, capture_output=True, env=linux.outside(), **hidden).returncode:
            return
        for name in os.listdir(folder):  # what the failed one left
            left = os.path.join(folder, name)
            shutil.rmtree(left) if os.path.isdir(left) and not os.path.islink(left) else os.remove(left)
    raise ModError("archive_bad" if tried or extension(path) == ".zip" else "archive_no_program")


def files_in(folder):
    """Every file's path from `folder`, with "/". Links are refused: they could lead anywhere on this PC"""
    found = []
    for current, folders, names in os.walk(folder):
        for name in folders + names:
            full = os.path.join(current, name)
            if os.path.islink(full):
                raise ModError("archive_unsafe", name=name)
            if name in names:
                found.append(os.path.relpath(full, folder).replace(os.sep, "/"))
    return sorted(found, key=str.lower)


class Mod:
    """A mod's files, from an archive (unpacked to a temporary folder) or a folder. Use it in a `with`, or close() it"""

    def __init__(self, path):
        self.temporary = None
        self.name = clean_name(os.path.basename(os.path.normpath(path)), os.path.isdir(path))
        try:
            if os.path.isdir(path):
                self.folder = path
            elif extension(path) in SCRIPTS + ARCHIVES:
                self.temporary = self.folder = tempfile.mkdtemp(prefix="carlnx-mod-")
                if extension(path) in SCRIPTS:
                    shutil.copyfile(path, os.path.join(self.folder, os.path.basename(path)))
                elif zipfile.is_zipfile(path):
                    _unpack_zip(path, self.folder)
                else:
                    _unpack_other(os.path.abspath(path), self.folder)
            else:
                raise ModError("archive_unknown")
            self.files = files_in(self.folder)
        except (zipfile.BadZipFile, NotImplementedError, EOFError) as problem:
            self.close()
            raise ModError("archive_bad") from problem
        except BaseException:
            self.close()
            raise

    def path(self, name):
        return os.path.join(self.folder, *name.split("/"))

    def close(self):
        if self.temporary:
            shutil.rmtree(self.temporary, ignore_errors=True)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def readme(self):
        texts = [name for name in self.files if extension(name) in (".txt", ".md") and not _after(name, "cleo")]
        texts.sort(key=lambda name: (not re.search(r"read|baca|install", name, re.I), name.count("/")))
        if not texts:
            return ""
        with open(self.path(texts[0]), "rb") as file:
            data = file.read(100000)
        for encoding in ("utf-16" if data[:2] in (b"\xff\xfe", b"\xfe\xff") else "utf-8-sig", "cp1252"):
            try:
                return data.decode(encoding)
            except UnicodeDecodeError:
                pass
        return data.decode("latin-1")


def clean_name(name, is_folder=False):
    """A folder's name for Mod Loader: nothing that FAT or modloader.ini takes for something else"""
    if not is_folder and extension(name) in SCRIPTS + ARCHIVES:
        name = os.path.splitext(name)[0]
    name = re.sub(r"(_\d{6,})+$", "", name)  # libertycity.net's numbers
    name = re.sub(r"[^\w .,()+&'!-]", "_", name, flags=re.ASCII)
    return name.strip(" .")[:60].strip(" .") or "Mod"


# ---- what a script says about itself


def _load_checker():
    spec = importlib.util.spec_from_file_location("check_cs", os.path.join(ROOT, "tools", "check-cs.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


CHECK = _load_checker()
KEY_NAMES = {1: "LMB", 2: "RMB", 4: "MMB", 8: "BACKSPACE", 9: "TAB", 13: "ENTER", 16: "SHIFT", 17: "CTRL", 18: "ALT", 27: "ESC", 32: "SPACE",
             33: "PGUP", 34: "PGDN", 35: "END", 36: "HOME", 37: "LEFT", 38: "UP", 39: "RIGHT", 40: "DOWN", 45: "INSERT", 46: "DELETE"}
# as in cleo/keys.ini's first version (CLEO's game.cpp)
DEFAULT_KEYS = {"LMB": "A", "RMB": "R", "SPACE": "B", "SHIFT": "Y", "F": "X", "ENTER": "X", "C": "L3",
                "UP": "UP", "DOWN": "DOWN", "LEFT": "LEFT", "RIGHT": "RIGHT"}
BUTTONS = ("A", "B", "X", "Y", "L", "R", "ZL", "ZR", "L3", "R3", "PLUS", "MINUS", "UP", "DOWN", "LEFT", "RIGHT")
FREE = ["MINUS+" + one for one in ("UP", "RIGHT", "DOWN", "LEFT", "L", "R", "ZL", "ZR", "A", "B", "X", "Y")]


def key_name(code):
    """As CLEO's key_name in game.cpp"""
    code = 16 + (code - 160) // 2 if 160 <= code <= 165 else code  # the left and right ones are the plain one
    if code in KEY_NAMES:
        return KEY_NAMES[code]
    if 48 <= code <= 57 or 65 <= code <= 90:
        return chr(code)
    if 96 <= code <= 105:
        return "NUM%d" % (code - 96)
    return "F%d" % (code - 111) if 112 <= code <= 123 else "0x%02X" % code


def good_buttons(text):
    parts = [part.strip().upper() for part in text.split("+")]
    return "+".join(parts) if all(part in BUTTONS for part in parts) else ""


class ScriptInfo:
    """verdict: "works", "may_stop", "cant" or "unchecked"; stops and notes: check-cs.py's texts; story: variables of the game's
    own scripts that it writes, which can change the story in the save; keys and cheats that it asks for; other_keys: it also asks for keys that it works out while it runs; pad: how many times it reads the gamepad"""

    def __init__(self, data, commands=None, port=None):
        self.verdict, self.stops, self.notes, self.story = "unchecked", [], [], []
        self.keys, self.cheats, self.other_keys, self.pad = [], [], False, 0
        self.moves = False  # it looks for files in a folder that it chooses while it runs
        if not commands:
            found = re.findall(rb"(?i)(?:cleo:?|modloader|root:)[\\/][ -~]{1,200}", data)
            self.names = {one.decode("ascii") for one in found}
            return
        script = CHECK.Script(data, commands)
        found, _ = CHECK.check(script, port)
        self.stops = sorted({text for _, kind, text in found if kind == CHECK.STOP})
        self.notes = sorted({text for _, kind, text in found if kind == "note"})
        self.story = sorted({text for _, kind, text in found if kind == CHECK.STORY}, key=lambda text: int(text[1:]))
        stops = {at for at, kind, _ in found if kind == CHECK.STOP}
        self.verdict = "works" if not stops else "cant" if stops & script.always() else "may_stop"
        self.names = set()
        for number, arguments in script.found.values():
            self.names.update(value for _, value in arguments if isinstance(value, str) and re.search(r"[\\/.]", value))
            if number == 0x0AB0 and arguments:
                kind, value = arguments[0]
                if kind in CHECK.INT and 0 < value < 256:
                    self.keys.append(key_name(value))
                else:
                    self.other_keys = True
            elif number == 0x0ADC and arguments and isinstance(arguments[0][1], str):
                self.cheats.append(arguments[0][1].upper())
            elif number == 0x00E1:
                self.pad += 1
            elif number == 0x0A99:
                self.moves = True
        self.keys, self.cheats = sorted(set(self.keys)), sorted({one for one in self.cheats if re.fullmatch(r"[A-Z0-9]+", one)})

    @property
    def own_pad(self):
        """A trainer made for a gamepad too: with keys as well, a button would do two things at once"""
        return bool(self.pad and len(set(self.keys)) > len(FREE))


def command_list():
    """Sanny Builder's list of commands, downloaded once. None without a connection"""
    try:
        return CHECK.library(None)
    except (OSError, ValueError, KeyError):
        return None


# ---- where each file goes


def _after(path, folder):
    """The rest of `path` after a folder of that name, or None"""
    parts = path.split("/")
    for i, part in enumerate(parts[:-1]):
        if part.lower() == folder:
            return "/".join(parts[i + 1:])
    return None


def _named_place(name):
    """A script's text as a place on the console, or None"""
    path = name.replace("\\", "/").strip("/ ")
    path = re.sub(r"^cleo:", "cleo", re.sub(r"^root:/*", "", path, flags=re.I), flags=re.I)
    parts = path.split("/")
    if ":" in path or any(part.strip(" .") == "" for part in parts):
        return None
    if parts[0].lower() in ("cleo", "modloader"):
        parts[0] = parts[0].lower()
    return "/".join(parts)


def allowed(place):
    low = place.lower()
    parts = low.split("/")
    return (all(part.strip(" .") for part in parts) and not low.startswith(PROTECTED) and low not in PROTECTED_FILES
            and extension(low) not in PROGRAMS and not low.endswith(".symbols.txt") and (len(parts) > 1 or extension(low) not in ("", ".log")))


def _places_named(infos):
    """Files (last part: the whole place) and folders that the scripts name"""
    files, folders = {}, set()
    for info in infos:
        for name in info.names:
            place = _named_place(name)
            if not place:
                continue
            parts = place.split("/")
            if (len(parts) > 1 or not info.moves) and extension(parts[-1]) and not re.search(r"[%*?~]", parts[-1]):
                files.setdefault(parts[-1].lower(), place)
            folder = "/".join(parts[:-1] if extension(parts[-1]) or re.search(r"[%*?~]", parts[-1]) else parts)
            if folder.lower() not in ("", "cleo", "modloader", "cleo/cleo_text") and not re.search(r"[%*?~]", folder):
                folders.add(folder)
    return files, sorted(folders, key=len, reverse=True)


def sort_files(files, name, infos=()):
    """({file: its place}, {file: why it's left out}): "program", "document" or "archive", "settings" """
    placed, left = {}, {}
    has_script = any(extension(one) in SCRIPTS for one in files)
    programs = {os.path.splitext(one)[0].lower() for one in files if extension(one) in PROGRAMS}
    named, named_folders = _places_named(infos)
    top = 0  # folders around everything, which mean nothing
    split = [one.split("/") for one in files]
    while split and all(len(parts) > top + 1 and parts[top] == split[0][top] for parts in split):
        folder = split[0][top].lower()
        if folder in GAME_FOLDERS + ("cleo", "modloader") or folder.endswith(".img"):
            break
        top += 1
    script_folders = sorted({os.path.dirname(one) for one in files if extension(one) in SCRIPTS and _after(one, "cleo") is None}, key=len, reverse=True)

    for one in files:
        kind, base = extension(one), one.rsplit("/", 1)[-1]
        in_cleo, in_modloader = _after(one, "cleo"), _after(one, "modloader")
        if kind in PROGRAMS or os.path.splitext(one)[0].lower() in programs:
            left[one] = "program"
        elif kind in ARCHIVES:
            left[one] = "archive"
        elif base.lower() in ("thumbs.db", "desktop.ini", ".ds_store") or one.startswith("__MACOSX/"):
            left[one] = "document"
        elif in_cleo is not None:
            placed[one] = "cleo/" + re.sub(r"^cleo_(text|modules|saves)/", lambda name: name[0].lower(), in_cleo, flags=re.I)
        elif kind in SCRIPTS:
            placed[one] = "cleo/" + base
        elif kind in DOCUMENTS and base.lower() not in named:
            left[one] = "document"
        elif in_modloader is not None and "/" in in_modloader:
            placed[one] = "modloader/" + in_modloader
        elif base.lower() in named and allowed(named[base.lower()]):
            placed[one] = named[base.lower()][:-len(base)] + base  # its own upper and lower case
        else:
            for folder in named_folders:  # ".../RZL-Trainer/Music/a.mp3", with "cleo\RZL-Trainer" named
                rest = _after(one, folder.rsplit("/", 1)[-1].lower())
                if rest and allowed(folder + "/" + rest):
                    placed[one] = folder + "/" + rest
                    break
            else:
                beside = next((folder for folder in script_folders if one.startswith(folder + "/") or not folder), None)
                in_game_folder = any(_after(one, folder) is not None for folder in GAME_FOLDERS)
                if has_script and kind == ".fxt":
                    placed[one] = "cleo/cleo_text/" + base
                elif has_script and kind == ".txt" and not any(extension(other) in STREAMED + (".img",) for other in files):
                    left[one] = "document"
                elif (beside is not None and kind not in GAME_FILES + (".txt",) and base.lower() not in GAME_DATA and not in_game_folder
                      and not re.search(r"\.img/", one, re.I)):
                    placed[one] = "cleo/" + one[len(beside):].lstrip("/")
                else:
                    placed[one] = "modloader/%s/%s" % (name, "/".join(one.split("/")[top:]))
    if not any(extension(one) != ".txt" for one in placed):  # only a readme is no mod
        left.update((one, "document") for one in placed)
        placed = {}
    for one, place in list(placed.items()):
        if not allowed(place):
            left[one] = "settings"
            del placed[one]
        elif re.search(r'[\\:*?"<>|\x00-\x1f]', place) or any(part != part.rstrip(" .") for part in place.split("/")):
            raise ModError("name_bad", name=one)
    return placed, left


def find_variants(mod, placed):
    """[(folder, [its options])]: the options have different files for the same thing, so only one can be used. "" is what
    lies in the folder itself"""
    same = {}
    for one, place in placed.items():
        low = place.lower()
        loose = low.startswith("modloader/") and extension(low) in STREAMED
        same.setdefault(low.rsplit("/", 1)[-1] if loose else low, []).append(one)
    groups = {}
    for files in same.values():
        if len(files) < 2 or len({sha256(mod.path(one)) for one in files}) < 2:
            continue
        split = [one.split("/") for one in files]
        depth = 0
        while len({tuple(parts[:depth + 1]) for parts in split}) == 1:
            depth += 1
        options = {parts[depth] if len(parts) > depth + 1 else "" for parts in split}
        if len(options) > 1:
            groups.setdefault("/".join(split[0][:depth]), set()).update(options)
    return [(folder, sorted(options)) for folder, options in sorted(groups.items())]


def without_variants(files, variants, choices):
    """The files that stay when `choices` ({folder: option}) are used"""
    kept = list(files)
    for folder, options in variants:
        choice, start = choices.get(folder, options[0]), folder + "/" if folder else ""
        names = {one[len(start + choice) + 1:].lower() for one in files if choice and one.startswith(start + choice + "/")}
        for option in options:
            if option and option != choice:
                kept = [one for one in kept if not one.startswith(start + option + "/")]
            elif not option and choice:
                kept = [one for one in kept if not (one.startswith(start) and "/" not in one[len(start):] and one[len(start):].lower() in
                                                    {name.rsplit("/", 1)[-1] for name in names})]
    return kept


# ---- the console's folder: an SD card, or a folder to copy there


def game_folder(path):
    """The game's folder for what the player chose: the card, or the folder itself"""
    if os.path.isfile(os.path.join(path, "gta_sa.nro")) or os.path.basename(os.path.normpath(path)).lower() == "carlnx":
        return path
    return os.path.join(path, "switch", "CarlNX")


def on_disk(game, place):
    """The path of `place`, in the upper and lower case that's already there: an SD card has no two names that differ in that"""
    path = game
    for part in place.split("/"):
        exact = os.path.join(path, part)
        if not os.path.lexists(exact) and os.path.isdir(path):
            exact = next((os.path.join(path, one) for one in os.listdir(path) if one.lower() == part.lower()), exact)
        path = exact
    return path


def _write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path + ".new", "wb") as file:
        file.write(data)
    os.replace(path + ".new", path)


def records(game):
    """{the mod's name: its record}"""
    found, folder = {}, on_disk(game, RECORDS)
    for name in sorted(os.listdir(folder), key=str.lower) if os.path.isdir(folder) else ():
        if name.endswith(".json"):
            try:
                with open(os.path.join(folder, name), encoding="utf-8") as file:
                    record = json.load(file)
                if record["schema_version"] == 1:
                    found[record["name"]] = record
            except (OSError, ValueError, KeyError, TypeError):
                continue
    return found


def _save_record(game, record):
    _write(on_disk(game, "%s/%s.json" % (RECORDS, record["name"])), (json.dumps(record, indent=1, ensure_ascii=False) + "\n").encode())


def _record_of(game, name):
    return next((one for one in records(game).values() if one["name"].lower() == name.lower()), None)


def _now_at(record, place):
    return OFF + place[len("cleo"):] if place in record["off"] else place


class Plan:
    """What an install would do. The window shows it, and changes `keys`, `pads` and `cheats`"""

    def __init__(self, mod, game, name=None, choices=None, commands=None):
        self.mod, self.game, self.name = mod, game, clean_name(name or mod.name, True)
        port = CHECK.Port() if commands else None
        self.infos = {}
        for one in mod.files:
            if extension(one) in SCRIPTS:
                with open(mod.path(one), "rb") as file:
                    self.infos[one] = ScriptInfo(file.read(), commands, port)
        placed, _ = sort_files(mod.files, self.name, self.infos.values())
        self.variants = find_variants(mod, placed)
        kept = without_variants(mod.files, self.variants, choices or {})
        self.infos = {one: info for one, info in self.infos.items() if one in kept}
        self.placed, self.left = sort_files(kept, self.name, self.infos.values())
        self.left.update((one, "variant") for one in mod.files if one not in kept)
        self.infos = {one: info for one, info in self.infos.items() if one in self.placed}
        if len({place.lower() for place in self.placed.values()}) != len(self.placed):  # two alike, of the same content or by a script's name
            seen = set()
            for one, place in list(self.placed.items()):
                if place.lower() in seen:
                    self.left[one] = "variant"
                    del self.placed[one]
                seen.add(place.lower())

        taken = self._taken()
        self.pads, self.keys, self.cheats = {}, {}, {}  # {script: bool}, {script: {key: buttons}}, {word: buttons}
        for one, info in self.infos.items():
            script = self.placed[one].rsplit("/", 1)[-1]
            self.pads[script] = info.own_pad
            self.keys[script] = {key: DEFAULT_KEYS.get(key) or self._free(taken) for key in info.keys}
            for word in info.cheats:
                self.cheats.setdefault(word, self._free(taken))

    def _taken(self):
        """Buttons that keys.ini and the other mods have"""
        folder, texts = on_disk(self.game, "cleo/keys"), []
        paths = [on_disk(self.game, "cleo/keys.ini")]
        if os.path.isdir(folder):
            paths += [os.path.join(folder, one) for one in os.listdir(folder) if one.lower() != self.name.lower() + ".ini"]
        for path in paths:
            if os.path.isfile(path):
                with open(path, encoding="latin-1") as file:
                    texts += [line for line in file if not line.lstrip().startswith(";")]
        return {good_buttons(line.split("=", 1)[1]) for line in texts if "=" in line}

    @staticmethod
    def _free(taken):
        found = next((one for one in FREE if one not in taken), "")
        taken.add(found)
        return found

    def clashes(self):
        """{place: the mod that has it, or "" for the player's own file}, for other content than this mod's"""
        found, others = {}, [one for one in records(self.game).values() if one["name"].lower() != self.name.lower()]
        mine = _record_of(self.game, self.name)
        for one, place in self.placed.items():
            path = on_disk(self.game, place)
            if os.path.isdir(path):
                raise ModError("name_folder", name=place)
            if not os.path.isfile(path) or (mine and place.lower() in {own.lower() for own in mine["files"]}):
                continue
            if sha256(path) != sha256(self.mod.path(one)):
                found[place] = next((other["name"] for other in others if place.lower() in {own.lower() for own in other["files"]}), "")
        return found


def keys_text(pads, keys, cheats):
    lines = ["; Written by CarlNX Mod Manager. What you set in cleo/keys.ini wins over this."]
    for script in keys:
        own = {key: good_buttons(value) for key, value in keys[script].items() if good_buttons(value)}
        if pads.get(script):
            lines += ["", "[%s]" % script, "PAD = REAL"]
        elif own:
            lines += ["", "[%s]" % script] + ["%s = %s" % one for one in own.items()]
    words = {word: good_buttons(value) for word, value in cheats.items() if good_buttons(value)}
    if words:
        lines += ["", "[Cheats]"] + ["%s = %s" % one for one in words.items()]
    return "\r\n".join(lines) + "\r\n" if len(lines) > 1 else ""


def install(plan, replace=(), progress=None):
    """Copies the mod. Files of others stay, except the places in `replace`: those are kept aside until the mod is removed.
    Returns the record"""
    if not plan.placed:
        raise ModError("nothing_works")
    game, clashes = plan.game, plan.clashes()
    os.makedirs(game, exist_ok=True)
    before = _record_of(game, plan.name)
    if before:
        replace = set(replace) | set(before["replaced"])
        remove(game, plan.name)
        clashes = plan.clashes()
    copies = {place: plan.mod.path(one) for one, place in plan.placed.items() if place not in clashes or place in replace}
    if sum(os.path.getsize(one) for one in copies.values()) + (16 << 20) > shutil.disk_usage(game).free:
        raise ModError("disk_full")
    others = {place.lower() for one in records(game).values() for place in one["files"]}
    record = {"schema_version": 1, "name": plan.name, "files": {}, "replaced": {}, "made": [], "off": [], "priority": 50,
              "pads": plan.pads, "keys": plan.keys, "cheats": plan.cheats,
              "folders": sorted({place.split("/")[1] for place in copies if place.startswith("modloader/")})}
    for place, source in list(copies.items()):
        path = on_disk(game, place)
        if os.path.isfile(path) and place not in clashes:  # the same file: the player's stays theirs, another mod's is shared
            if place.lower() in others:
                record["files"][place] = sha256(source)
            del copies[place]
        else:
            record["files"][place] = sha256(source)
        if place in clashes and place in copies:
            record["replaced"][place] = sha256(path)
    folders = set()
    for place in list(copies) + ["%s/x" % RECORDS, "cleo/keys/x"]:
        parts = place.split("/")[:-1]
        folders.update("/".join(parts[:i + 1]) for i in range(len(parts)))
    record["made"] = sorted((one for one in folders if not os.path.isdir(on_disk(game, one))), key=len, reverse=True)
    _save_record(game, record)  # first: an install that's cut short can still be removed
    try:
        for i, (place, source) in enumerate(copies.items()):
            path = on_disk(game, place)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            if place in record["replaced"]:
                aside = _aside(game, record, place)
                os.makedirs(os.path.dirname(aside), exist_ok=True)
                os.replace(path, aside)
            shutil.copyfile(source, path + ".new")
            os.replace(path + ".new", path)
            if progress:
                progress(i + 1, len(copies))
        set_keys(game, record, plan.pads, plan.keys, plan.cheats)
    except BaseException:
        remove(game, plan.name)
        raise
    return record


def _aside(game, record, place):
    return os.path.join(on_disk(game, RECORDS), record["name"] + ".replaced", *place.split("/"))


def set_keys(game, record, pads, keys, cheats):
    place = "cleo/keys/%s.ini" % record["name"]
    text = keys_text(pads, keys, cheats)
    path = on_disk(game, place)
    if text:
        _write(path, text.encode())
        record["files"][place] = hashlib.sha256(text.encode()).hexdigest()
    elif place in record["files"]:
        del record["files"][place]
        if os.path.isfile(path):
            os.remove(path)
    record.update(pads=pads, keys=keys, cheats=cheats)
    _save_record(game, record)


def remove(game, name):
    """Returns the places that stay, because they were changed since the install (a script's settings, for example)"""
    record, stay = _record_of(game, name), []
    if not record:
        return stay
    others = [one for one in records(game).values() if one["name"] != record["name"]]
    for place, digest in record["files"].items():
        path = on_disk(game, _now_at(record, place))
        if os.path.isfile(path + ".new"):  # an install that was cut short
            os.remove(path + ".new")
        for other in others:  # what another mod replaced was this one's: it's not wanted back
            if other["replaced"].get(place) == digest:
                del other["replaced"][place]
                aside = _aside(game, other, place)
                if os.path.isfile(aside):
                    os.remove(aside)
                _save_record(game, other)
        shared = any(place.lower() == one.lower() for other in others for one in other["files"])
        kept_aside = place in record["replaced"] and os.path.isfile(_aside(game, record, place))
        if os.path.isfile(path) and (kept_aside or not shared):
            if sha256(path) == digest:
                if kept_aside and not record["off"]:
                    os.replace(_aside(game, record, place), path)  # at once, so that its name's upper and lower case stays
                else:
                    os.remove(path)
            elif not kept_aside:
                stay.append(place)
                continue
            else:  # changed, and the player's own from before is aside: both stay
                os.replace(path, path + ".changed")
                stay.append(place + ".changed")
        aside = _aside(game, record, place)
        if place in record["replaced"] and os.path.isfile(aside) and not os.path.exists(path):
            os.makedirs(os.path.dirname(on_disk(game, place)), exist_ok=True)
            os.replace(aside, on_disk(game, place))
    for folder in record["folders"]:
        if not any(folder in other["folders"] for other in others):
            set_priority(game, folder, None)
    aside = os.path.join(on_disk(game, RECORDS), record["name"] + ".replaced")
    for current, _, _ in os.walk(aside, topdown=False) if os.path.isdir(aside) else ():
        if not os.listdir(current):
            os.rmdir(current)
    os.remove(on_disk(game, "%s/%s.json" % (RECORDS, record["name"])))
    for folder in [OFF] + record["made"]:
        path = on_disk(game, folder)
        if os.path.isdir(path) and not os.listdir(path):
            os.rmdir(path)
        elif os.path.isdir(path):  # another mod uses it: the last one takes it away
            for other in others:
                if folder not in other["made"]:
                    other["made"] = sorted(other["made"] + [folder], key=len, reverse=True)
                    _save_record(game, other)
    return stay


# ---- on, off and priority


def priority_text(text, folder, value):
    """modloader.ini with that mod's priority, or without its line for None"""
    lines, section, profile = text.splitlines(), "", "default"
    for line in lines:
        plain = line.split(";", 1)[0].strip()
        if plain.startswith("["):
            section = plain[1:].split("]")[0].lower()
        elif section == "folder.config" and plain.split("=")[0].strip().lower() == "profile" and "=" in plain:
            profile = plain.split("=", 1)[1].strip()
    wanted, section, result, end = "profiles.%s.priority" % profile.lower(), "", [], None
    for line in lines:
        plain = line.split(";", 1)[0].strip()
        if plain.startswith("["):
            section = plain[1:].split("]")[0].lower()
        elif section == wanted and plain.split("=")[0].strip().lower() == folder.lower():
            continue
        result.append(line)
        if section == wanted and line.strip():
            end = len(result)
    if value is not None:
        if end is None:
            result += ([""] if result else []) + ["[Profiles.%s.Priority]" % profile.title()]
            end = len(result)
        result.insert(end, "%s=%d" % (folder, value))
    return "\r\n".join(result) + "\r\n" if result else ""


def set_priority(game, folder, value):
    path = on_disk(game, "modloader/modloader.ini")
    data = b""
    if os.path.isfile(path):
        with open(path, "rb") as file:
            data = file.read()
    text = data.decode("latin-1")
    new = priority_text(text, folder, value)
    if [line for line in new.splitlines()] != text.splitlines():
        _write(path, new.encode("latin-1"))


def set_mod(game, name, on=None, priority=None):
    record = _record_of(game, name)
    if priority is not None:
        record["priority"] = max(1, min(100, priority))
    if on is not None:
        scripts = [one for one in record["files"] if one.count("/") == 1 and one.startswith("cleo/") and extension(one) in SCRIPTS]
        for place in scripts:
            here, there = on_disk(game, place), on_disk(game, OFF + place[len("cleo"):])
            source, target = (there, here) if on else (here, there)
            if os.path.isfile(source) and not os.path.exists(target):
                os.makedirs(os.path.dirname(target), exist_ok=True)
                os.replace(source, target)
        record["off"] = [] if on else scripts
        record["disabled"] = not on
    for folder in record["folders"]:
        value = 0 if record.get("disabled") else record["priority"]
        set_priority(game, folder, None if value == 50 else value)
    _save_record(game, record)
    return record


# ---- the three tools themselves


class Package:
    """What tools/make-package.py made: a .zip, or the folder in it"""
    PLACES = {"switch/CarlNX-ASI/CarlNX-ASI.nro": "../CarlNX-ASI/CarlNX-ASI.nro", "switch/CarlNX/modloader.asi": "modloader.asi",
              "switch/CarlNX/cleo.asi": "cleo.asi", "switch/CarlNX/modloader/modloader.ini": "modloader/modloader.ini"}

    def __init__(self, path):
        try:
            with zipfile.ZipFile(path) as archive:
                names = {name.split("/", 1)[1]: name for name in archive.namelist() if "/" in name}
                manifest = json.loads(archive.read(names["carlnx_mods.json"]))
                self.version, self.pinned = manifest["version"], manifest.get("game")
                self.files = {}
                for one in manifest["files"]:
                    data = archive.read(names[one["path"]])
                    if one["path"] not in self.PLACES or hashlib.sha256(data).hexdigest() != one["sha256"]:
                        raise ValueError(one["path"])
                    self.files[self.PLACES[one["path"]]] = data
        except (OSError, ValueError, KeyError, IndexError, TypeError, zipfile.BadZipFile) as problem:
            raise ModError("package_bad") from problem

    def install(self, game):
        nro = os.path.join(game, "gta_sa.nro")
        if self.pinned and (not os.path.isfile(nro) or sha256(nro) != self.pinned["gta_sa.nro"]):
            raise ModError("package_other_game")
        for place, data in self.files.items():
            path = os.path.normpath(os.path.join(game, *place.split("/")))
            if place != "modloader/modloader.ini" or not os.path.exists(path):  # the player's settings
                _write(path, data)
        os.makedirs(os.path.join(game, "cleo"), exist_ok=True)  # CLEO does nothing without it

    def state(self, game):
        """"none", "same" or "other" """
        paths = {place: os.path.normpath(os.path.join(game, *place.split("/"))) for place in self.files if not place.endswith(".ini")}
        there = [os.path.isfile(path) for path in paths.values()]
        if not any(there):
            return "none"
        same = all(there) and all(sha256(path) == hashlib.sha256(self.files[place]).hexdigest() for place, path in paths.items())
        return "same" if same else "other"


def find_package():
    """The one in the released program, or the newest that make-package.py made"""
    folder = os.path.join(ROOT, "build")
    names = [one for one in (os.listdir(folder) if os.path.isdir(folder) else ()) if re.fullmatch(r"CarlNX-Mods_v[\d.]+\.zip", one)]
    names.sort(key=lambda one: version_numbers(one[13:-4]))
    return os.path.join(folder, names[-1]) if names else None


def version_numbers(text):
    return tuple(int(one) for one in re.findall(r"\d+", text))


def game_state(game, checked, version):
    """Whether this CarlNX can run mods: (state, its version or ""). `checked` is checked.json, `version` CarlNX-Mods'"""
    nro, symbols = os.path.join(game, "gta_sa.nro"), os.path.join(game, "gta_sa.elf.symbols.txt")
    if not os.path.isfile(nro):
        return "no_game", ""
    digest = sha256(nro)
    known = next((one for one in checked["carlnx"] if one["gta_sa.nro"] == digest), None)
    name = known["version"] if known else ""
    if not os.path.isfile(symbols):
        return "no_symbols", name
    if not known:
        return "not_checked", ""
    if sha256(symbols) != known["gta_sa.elf.symbols.txt"]:
        return "wrong_symbols", name
    return ("mods_too_old" if version_numbers(known["mods"]) > version_numbers(version) else "checked"), name


def log_lines(game):
    """(the lines of the last start that say something went wrong, the whole log)"""
    path = os.path.join(game, "user", "asi_loader.log")
    if not os.path.isfile(path):
        return [], ""
    with open(path, encoding="utf-8", errors="replace") as file:
        text = file.read()
    bad = re.compile(r"left out|can't|no plugins|asks for|stopped|there is no|isn't|skipped|over \d+", re.I)
    return list(dict.fromkeys(line for line in text.splitlines() if bad.search(line))), text
