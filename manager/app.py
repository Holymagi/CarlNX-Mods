#!/usr/bin/env python3
"""CarlNX Mod Manager: the window. mods.py does the work."""
import json
import os
import queue
import sys
import threading
import tkinter
import urllib.request
from tkinter import filedialog, messagebox

import customtkinter as ctk

import linux
import mods

CHECKED_URL = "https://raw.githubusercontent.com/Holymagi/CarlNX-Mods/main/checked.json"
GREEN, AMBER, RED, GREY = "#16A34A", "#D97706", "#DC2626", "#6B7280"
DARK = {GREEN: "#15803D", AMBER: "#B45309", RED: "#B91C1C", GREY: "#4B5563"}
VERDICTS = {"works": GREEN, "may_stop": AMBER, "cant": RED, "unchecked": GREY}
# Keys that keys.ini has only by number, on a US keyboard
SIGNS = {"0xBA": ";", "0xBB": "=", "0xBC": ",", "0xBD": "-", "0xBE": ".", "0xBF": "/", "0xC0": "`", "0xDB": "[", "0xDC": "\\", "0xDD": "]", "0xDE": "'"}
STATES = {"checked": GREEN, "not_checked": AMBER}

TEXTS = {
    "EN": {
        "target": "SD card, or a folder to copy to it later", "browse": "Browse…", "tab_add": "Add a mod", "tab_mods": "My mods", "tab_log": "Last log",
        "state_no_target": "Choose your SD card first. For DBI/MTP, choose an empty folder on this PC and copy it to the card afterwards.",
        "state_no_game": "There is no gta_sa.nro here: fine for a folder that you copy to the card later.",
        "state_no_symbols": "CarlNX {version}: gta_sa.elf.symbols.txt is missing, so no mod can load. Get it from the same CarlNX release as gta_sa.nro.",
        "state_wrong_symbols": "CarlNX {version}: gta_sa.elf.symbols.txt is from another version, so no mod can load.",
        "state_not_checked": "This CarlNX version isn't checked with these mods tools yet. Back up your saves (user/) before you play.",
        "state_mods_too_old": "CarlNX {version} needs newer mods tools: get the new release of CarlNX-Mods.",
        "state_checked": "CarlNX {version}: checked with these mods tools.",
        "tools_none": "Mods tools: not installed.", "tools_same": "Mods tools {version}: installed.", "tools_other": "Mods tools: another version is installed.",
        "tools_no_package": "Mods tools: no package found next to this program.", "tools_install": "Install the mods tools {version}",
        "tools_done": "The mods tools are installed. Start “CarlNX (mods)” to play with mods.",
        "add_hint": "Choose a mod for the PC game as you downloaded it. Its files stay as they are: they are only put in the right folders.",
        "choose_archive": "Choose a file…", "choose_folder": "Choose a folder…", "archives": "Mods", "all_files": "All files",
        "working": "Working…", "name": "Name", "variant": "Pick one version", "variant_in": "Pick one version in {folder}", "variant_main": "(the main files)",
        "verdict_works": "should work", "verdict_may_stop": "may stop", "verdict_cant": "can't work", "verdict_unchecked": "not checked: no connection",
        "stops": "It stops if it gets to one of these:", "notes": "It goes on without these:",
        "story": "This script can change your story progress: it writes variables that the game's own missions use ({variables}). A mission may no longer start, and "
                 "that stays in your save after you remove the mod. Back up the user folder first.",
        "story_ask": "“{name}” can change the story progress in your save, and removing the mod doesn't bring it back.\n\nBack up the user folder first. Install it?",
        "keys": "Buttons for its keys", "keys_hint": "For example MINUS+UP. Buttons: {buttons}. Leave it empty for none.",
        "own_pad": "This script uses the gamepad by itself: give it the buttons, and no keys",
        "other_keys": "It also asks for keys that can't be read from it, from its settings for example. After playing, “Last log” names them.",
        "cheat": "typed word “{word}”", "bad_buttons": "“{value}” isn't a button. Buttons: {buttons}.",
        "files": "Files", "left_out": "Left out", "left_program": "a Windows program: can't run on the Switch", "left_document": "not needed to play",
        "left_archive": "an archive inside the mod: unpack it and add it by itself", "left_settings": "belongs to the game, the player or the mods tools",
        "left_variant": "another version, or the same file twice", "readme": "The mod's readme", "install": "Install",
        "nothing_works": "Nothing in this mod can work with CarlNX.",
        "done": "“{name}” is installed. Start “CarlNX (mods)” to play with it.", "done_folder": "Then copy what is in this folder to the SD card:\n{folder}",
        "clash_title": "Files that are already there", "clash": "These files are already there, with other content:\n\n{files}\n\nYes: use this mod's. They come back when you remove the mod.\nNo: keep those that are there.",
        "clash_own": "your own", "no_mods": "No mods yet that this program installed.", "priority": "Priority", "edit_keys": "Keys", "remove": "Remove",
        "remove_ask": "Remove “{name}”?", "remove_stay": "These files were changed since the install, so they stay:\n\n{files}", "save": "Save",
        "log_none": "No log here yet. It's user/asi_loader.log, from the last start of “CarlNX (mods)”.", "log_bad": "What went wrong", "log_good": "Nothing went wrong.", "log_all": "The whole log",
        "priority_hint": "Of two mods with the same file, the one with the higher priority wins (1 to 100).",
        "archive_password": "This archive has a password. Unpack it yourself and choose the folder.", "archive_unsafe": "This archive isn't safe: “{name}” leads outside of it.",
        "archive_bad": "This archive is damaged or can't be read. Unpack it yourself and choose the folder.",
        "archive_no_program": "No program here can unpack this archive (bsdtar or 7-Zip). Unpack it yourself and choose the folder.",
        "archive_unknown": "Choose a .zip, .7z, .rar or .cs file, or a folder.", "name_bad": "The SD card can't have a file named “{name}”.",
        "name_folder": "There is a folder named {name}, where this mod has a file.", "disk_full": "There isn't enough space.",
        "package_bad": "The mods tools' package is damaged. Download it again.", "package_other_game": "This package is for another CarlNX version.",
        "error": "It didn't work:\n\n{problem}",
    },
    "ID": {
        "target": "SD card, atau folder yang nanti disalin ke SD card", "browse": "Pilih…", "tab_add": "Tambah mod", "tab_mods": "Mod saya", "tab_log": "Log terakhir",
        "state_no_target": "Pilih SD card dulu. Untuk DBI/MTP, pilih folder kosong di PC ini, lalu salin isinya ke SD card.",
        "state_no_game": "Tidak ada gta_sa.nro di sini: tidak masalah untuk folder yang nanti disalin ke SD card.",
        "state_no_symbols": "CarlNX {version}: gta_sa.elf.symbols.txt tidak ada, jadi mod tidak bisa dimuat. Ambil dari rilis CarlNX yang sama dengan gta_sa.nro.",
        "state_wrong_symbols": "CarlNX {version}: gta_sa.elf.symbols.txt berasal dari versi lain, jadi mod tidak bisa dimuat.",
        "state_not_checked": "Versi CarlNX ini belum dicek dengan alat mod ini. Cadangkan save (user/) sebelum bermain.",
        "state_mods_too_old": "CarlNX {version} butuh alat mod yang lebih baru: unduh rilis baru CarlNX-Mods.",
        "state_checked": "CarlNX {version}: sudah dicek dengan alat mod ini.",
        "tools_none": "Alat mod: belum dipasang.", "tools_same": "Alat mod {version}: sudah dipasang.", "tools_other": "Alat mod: versi lain sudah dipasang.",
        "tools_no_package": "Alat mod: paket tidak ditemukan di sebelah program ini.", "tools_install": "Pasang alat mod {version}",
        "tools_done": "Alat mod sudah dipasang. Buka “CarlNX (mods)” untuk bermain dengan mod.",
        "add_hint": "Pilih mod untuk versi PC seperti saat diunduh. Isi file-nya tidak diubah, hanya ditaruh di folder yang benar.",
        "choose_archive": "Pilih file…", "choose_folder": "Pilih folder…", "archives": "Mod", "all_files": "Semua file",
        "working": "Sedang diproses…", "name": "Nama", "variant": "Pilih satu versi", "variant_in": "Pilih satu versi di {folder}", "variant_main": "(file utama)",
        "verdict_works": "seharusnya jalan", "verdict_may_stop": "mungkin berhenti", "verdict_cant": "tidak bisa jalan", "verdict_unchecked": "belum dicek: tidak ada koneksi",
        "stops": "Script berhenti jika sampai ke salah satu dari ini:", "notes": "Script tetap jalan tanpa ini:",
        "story": "Script ini bisa mengubah progres cerita: ia menulis variabel yang dipakai misi game ({variables}). Bisa jadi ada misi yang tidak bisa dimulai lagi, dan "
                 "perubahan itu tetap ada di save setelah mod dihapus. Cadangkan folder user dulu.",
        "story_ask": "“{name}” bisa mengubah progres cerita di save, dan menghapus mod tidak mengembalikannya.\n\nCadangkan folder user dulu. Pasang mod ini?",
        "keys": "Tombol untuk key keyboard-nya", "keys_hint": "Contoh: MINUS+UP. Tombol: {buttons}. Kosongkan jika tidak perlu.",
        "own_pad": "Script ini memakai gamepad sendiri: beri tombol aslinya, tanpa key keyboard",
        "other_keys": "Script ini juga memakai key yang tidak bisa dibaca dari sini, misalnya dari file setting-nya. Setelah bermain, lihat “Log terakhir”.",
        "cheat": "kata yang diketik “{word}”", "bad_buttons": "“{value}” bukan tombol. Tombol: {buttons}.",
        "files": "File", "left_out": "Tidak dipasang", "left_program": "program Windows: tidak bisa jalan di Switch", "left_document": "tidak diperlukan untuk bermain",
        "left_archive": "arsip di dalam mod: ekstrak lalu tambahkan sendiri", "left_settings": "milik game, pemain, atau alat mod",
        "left_variant": "versi lain, atau file yang sama dua kali", "readme": "Readme mod", "install": "Pasang",
        "nothing_works": "Tidak ada isi mod ini yang bisa jalan di CarlNX.",
        "done": "“{name}” sudah dipasang. Buka “CarlNX (mods)” untuk memainkannya.", "done_folder": "Lalu salin isi folder ini ke SD card:\n{folder}",
        "clash_title": "File sudah ada", "clash": "File ini sudah ada, dengan isi yang berbeda:\n\n{files}\n\nYa: pakai file dari mod ini. File lama kembali saat mod dihapus.\nTidak: pertahankan file yang sudah ada.",
        "clash_own": "milikmu", "no_mods": "Belum ada mod yang dipasang dengan program ini.", "priority": "Prioritas", "edit_keys": "Tombol", "remove": "Hapus",
        "remove_ask": "Hapus “{name}”?", "remove_stay": "File ini sudah berubah sejak dipasang, jadi tidak dihapus:\n\n{files}", "save": "Simpan",
        "log_none": "Belum ada log. File-nya user/asi_loader.log, dari terakhir kali “CarlNX (mods)” dibuka.", "log_bad": "Yang bermasalah", "log_good": "Tidak ada masalah.", "log_all": "Seluruh log",
        "priority_hint": "Jika dua mod punya file yang sama, prioritas yang lebih tinggi menang (1 sampai 100).",
        "archive_password": "Arsip ini memakai password. Ekstrak sendiri lalu pilih foldernya.", "archive_unsafe": "Arsip ini tidak aman: “{name}” mengarah ke luar arsip.",
        "archive_bad": "Arsip ini rusak atau tidak bisa dibaca. Ekstrak sendiri lalu pilih foldernya.",
        "archive_no_program": "Tidak ada program untuk mengekstrak arsip ini (bsdtar atau 7-Zip). Ekstrak sendiri lalu pilih foldernya.",
        "archive_unknown": "Pilih file .zip, .7z, .rar atau .cs, atau sebuah folder.", "name_bad": "SD card tidak bisa menyimpan file bernama “{name}”.",
        "name_folder": "Ada folder bernama {name}, padahal di mod ini namanya milik file.", "disk_full": "Ruang penyimpanan tidak cukup.",
        "package_bad": "Paket alat mod rusak. Unduh ulang.", "package_other_game": "Paket ini untuk versi CarlNX lain.",
        "error": "Tidak berhasil:\n\n{problem}",
    },
}


def settings_path():
    base = os.environ.get("APPDATA") if os.name == "nt" else os.environ.get("XDG_CONFIG_HOME") or os.path.expanduser("~/.config")
    return os.path.join(base or os.path.expanduser("~"), "carlnx-mod-manager", "settings.json")


def read_json(path, default):
    try:
        with open(path, encoding="utf-8") as file:
            data = json.load(file)
        return data if isinstance(data, dict) else default
    except (OSError, ValueError):
        return default


def checked_list():
    """The CarlNX versions that were checked: the newest list from GitHub, or the one that came with this program"""
    try:
        with urllib.request.urlopen(CHECKED_URL, timeout=8) as answer:
            data = json.loads(answer.read(1 << 20))
        if data["schema_version"] == 1 and all(one["gta_sa.nro"] and one["gta_sa.elf.symbols.txt"] and one["version"] and one["mods"] for one in data["carlnx"]):
            return data
    except (OSError, ValueError, KeyError, TypeError):
        pass
    return read_json(os.path.join(mods.ROOT, "checked.json"), {"carlnx": []})


class KeyRows(ctk.CTkFrame):
    """The keys and typed words of a mod's scripts, each with a field for its buttons"""

    def __init__(self, parent, tr, pads, keys, cheats, other_keys=()):
        super().__init__(parent, fg_color="transparent")
        self.tr, self.pads, self.fields = tr, {}, []
        self.grid_columnconfigure(1, weight=1)
        self.row = 0
        if any(keys.values()) or cheats or any(pads.values()):
            self.line(tr("keys"), bold=True)
            self.line(tr("keys_hint", buttons=" ".join(mods.BUTTONS)))
        for script, wanted in keys.items():
            if wanted or pads.get(script):
                self.line(script, bold=True)
                self.pads[script] = ctk.BooleanVar(value=pads.get(script, False))
                box = ctk.CTkCheckBox(self, text=tr("own_pad"), variable=self.pads[script])
                box.grid(row=self.row, column=0, columnspan=2, sticky="w", padx=8, pady=3)
                self.row += 1
            for key, buttons in wanted.items():
                self.field("%s  (%s)" % (SIGNS[key], key) if key in SIGNS else key, buttons, script, key)
            if script in other_keys:
                self.line(tr("other_keys"))
        for word, buttons in cheats.items():
            self.field(tr("cheat", word=word), buttons, None, word)

    def line(self, text, bold=False):
        label = ctk.CTkLabel(self, text=text, justify="left", anchor="w", wraplength=820, font=ctk.CTkFont(weight="bold" if bold else "normal"))
        label.grid(row=self.row, column=0, columnspan=2, sticky="w", padx=8, pady=(6 if bold else 0, 2))
        self.row += 1

    def field(self, label, buttons, script, name):
        ctk.CTkLabel(self, text=label).grid(row=self.row, column=0, sticky="w", padx=(8, 12), pady=2)
        value = ctk.StringVar(value=buttons)
        ctk.CTkEntry(self, textvariable=value, width=200).grid(row=self.row, column=1, sticky="w", pady=2)
        self.fields.append((script, name, value))
        self.row += 1

    def read(self, pads, keys, cheats):
        """Puts the fields' values in; raises ModError for one that isn't a button"""
        for script, name, value in self.fields:
            text = value.get().strip()
            good = mods.good_buttons(text) if text else ""
            if text and not good:
                raise mods.ModError("bad_buttons", value=text, buttons=" ".join(mods.BUTTONS))
            if script is None:
                cheats[name] = good
            else:
                keys[script][name] = good
        for script, value in self.pads.items():
            pads[script] = value.get()


class App(ctk.CTk):
    def __init__(self, first=None):
        super().__init__()
        self.settings = read_json(settings_path(), {})
        self.language = self.settings.get("language") if self.settings.get("language") in TEXTS else "EN"
        self.target = ctk.StringVar(value=self.settings.get("target", ""))
        self.answers, self.busy, self.commands = queue.Queue(), False, None
        self.mod = self.plan = self.key_rows = None
        self.checked = read_json(os.path.join(mods.ROOT, "checked.json"), {"carlnx": []})
        try:
            path = mods.find_package()
            self.package = mods.Package(path) if path else None
        except mods.ModError:
            self.package = None
        self.title("CarlNX Mod Manager")
        self.geometry("960x760")
        self.minsize(760, 560)
        if os.name == "nt":
            self.iconbitmap(os.path.join(mods.ROOT, "manager", "icon.ico"))
        else:
            self.icon = tkinter.PhotoImage(file=os.path.join(mods.ROOT, "manager", "icon.png"))
            self.iconphoto(True, self.icon)
        linux.wheel(self)
        self.protocol("WM_DELETE_WINDOW", self.close)
        self.build()
        self.after(50, self.poll)
        threading.Thread(target=lambda: self.answers.put((self.got_checked, checked_list())), daemon=True).start()
        if first:
            self.after(200, lambda: self.open_mod(first))

    # ---- helpers

    def tr(self, key, **details):
        return TEXTS[self.language][key].format(**details)

    def problem(self, problem):
        if isinstance(problem, mods.ModError):
            text = self.tr(problem.key, **problem.details)
        else:
            text = self.tr("error", problem="%s: %s" % (type(problem).__name__, problem))
        messagebox.showerror("CarlNX Mod Manager", text, parent=self)

    def work(self, job, done):
        """`job` in a thread, so that the window stays alive, then `done` with its result"""
        if self.busy:
            return
        self.busy = True
        self.status.configure(text=self.tr("working"))

        def run():
            try:
                self.answers.put((lambda result: self.finish(done, result), job()))
            except Exception as problem:  # shown to the player, whatever it is
                self.answers.put((lambda result: self.finish(self.problem, result), problem))
        threading.Thread(target=run, daemon=True).start()

    def finish(self, call, result):
        self.busy = False
        self.status.configure(text="")
        call(result)

    def poll(self):
        while not self.answers.empty():
            call, result = self.answers.get()
            call(result)
        self.after(50, self.poll)

    def close(self):
        if self.busy:  # never in the middle of a copy
            return
        if self.mod:
            self.mod.close()
        self.save_settings()
        self.destroy()

    def save_settings(self):
        try:
            os.makedirs(os.path.dirname(settings_path()), exist_ok=True)
            with open(settings_path(), "w", encoding="utf-8") as file:
                json.dump({"language": self.language, "target": self.target.get()}, file)
        except OSError:
            pass

    @property
    def game(self):
        return mods.game_folder(self.target.get()) if self.target.get() and os.path.isdir(self.target.get()) else None

    def button(self, parent, text, command, color=GREEN, **more):
        return ctk.CTkButton(parent, text=text, command=command, fg_color=color, hover_color=DARK[color], **more)

    # ---- the window

    def build(self):
        for child in self.winfo_children():
            child.destroy()
        self.grid_columnconfigure(0, weight=1)
        self.grid_rowconfigure(2, weight=1)
        head = ctk.CTkFrame(self, fg_color="transparent")
        head.grid(row=0, column=0, sticky="ew", padx=16, pady=(12, 4))
        head.grid_columnconfigure(1, weight=1)
        ctk.CTkLabel(head, text="CarlNX Mod Manager", font=ctk.CTkFont(size=20, weight="bold")).grid(row=0, column=0)
        self.status = ctk.CTkLabel(head, text="", text_color=AMBER)
        self.status.grid(row=0, column=1, sticky="e", padx=12)
        choice = ctk.CTkSegmentedButton(head, values=list(TEXTS), command=self.set_language)
        choice.set(self.language)
        choice.grid(row=0, column=2)

        card = ctk.CTkFrame(self)
        card.grid(row=1, column=0, sticky="ew", padx=16, pady=4)
        card.grid_columnconfigure(0, weight=1)
        ctk.CTkLabel(card, text=self.tr("target"), font=ctk.CTkFont(weight="bold")).grid(row=0, column=0, sticky="w", padx=12, pady=(8, 0))
        entry = ctk.CTkEntry(card, textvariable=self.target)
        entry.grid(row=1, column=0, sticky="ew", padx=(12, 6), pady=6)
        entry.bind("<Return>", lambda _: self.refresh())
        self.button(card, self.tr("browse"), self.choose_target, width=100).grid(row=1, column=1, padx=(0, 12))
        self.game_label = ctk.CTkLabel(card, text="", justify="left", anchor="w", wraplength=880)
        self.game_label.grid(row=2, column=0, columnspan=2, sticky="w", padx=12)
        self.tools_label = ctk.CTkLabel(card, text="", anchor="w")
        self.tools_label.grid(row=3, column=0, sticky="w", padx=12, pady=(0, 8))
        self.tools_button = self.button(card, "", self.install_tools)
        self.tools_button.grid(row=3, column=1, padx=(0, 12), pady=(0, 8))

        self.tabs = ctk.CTkTabview(self, command=self.refresh)
        self.tabs.grid(row=2, column=0, sticky="nsew", padx=16, pady=(4, 14))
        self.add_tab, self.mods_tab, self.log_tab = (self.tabs.add(self.tr(one)) for one in ("tab_add", "tab_mods", "tab_log"))
        for tab in (self.add_tab, self.mods_tab, self.log_tab):
            tab.grid_columnconfigure(0, weight=1)
            tab.grid_rowconfigure(1, weight=1)
        ctk.CTkLabel(self.add_tab, text=self.tr("add_hint"), justify="left", wraplength=560).grid(row=0, column=0, sticky="w", padx=6)
        self.button(self.add_tab, self.tr("choose_archive"), self.choose_archive).grid(row=0, column=1, padx=4, pady=6)
        self.button(self.add_tab, self.tr("choose_folder"), self.choose_mod_folder, GREY).grid(row=0, column=2, padx=4)
        self.preview = ctk.CTkScrollableFrame(self.add_tab)
        self.preview.grid(row=1, column=0, columnspan=3, sticky="nsew")
        self.preview.grid_columnconfigure(0, weight=1)
        self.install_button = self.button(self.add_tab, self.tr("install"), self.install_mod, state="disabled", height=36)
        self.install_button.grid(row=2, column=0, columnspan=3, sticky="ew", pady=(8, 0))
        ctk.CTkLabel(self.mods_tab, text=self.tr("priority_hint")).grid(row=0, column=0, sticky="w", padx=6)
        self.mod_list = ctk.CTkScrollableFrame(self.mods_tab)
        self.mod_list.grid(row=1, column=0, sticky="nsew")
        self.mod_list.grid_columnconfigure(1, weight=1)
        self.log = ctk.CTkTextbox(self.log_tab, wrap="word")
        self.log.grid(row=0, column=0, rowspan=2, sticky="nsew")
        self.refresh()
        if self.plan:
            self.show_plan()

    def set_language(self, language):
        if self.busy:
            return
        self.language = language
        self.save_settings()
        self.build()

    def refresh(self):
        game = self.game
        if not game:
            self.game_label.configure(text=self.tr("state_no_target"), text_color=AMBER)
        else:
            state, version = mods.game_state(game, self.checked, self.package.version if self.package else "999")
            self.game_label.configure(text=self.tr("state_" + state, version=version), text_color=STATES.get(state, GREY if state == "no_game" else RED))
        state = self.package.state(game) if self.package and game else "none"
        self.tools_label.configure(text=self.tr("tools_" + state, version=self.package.version) if self.package else self.tr("tools_no_package"))
        self.tools_button.configure(text=self.tr("tools_install", version=self.package.version if self.package else ""),
                                    state="normal" if self.package and game and state != "same" else "disabled")
        self.show_mods()
        self.show_log()

    def got_checked(self, checked):
        self.checked = checked
        self.refresh()

    def choose(self, title, start, kinds, done):
        """`done` with the file or folder that the player chooses"""
        def chosen(path):
            if path:
                done(path)
        program = linux.chooser()
        if program:
            self.work(lambda: linux.choose(linux.chooser_command(program, title, start, kinds)), chosen)
        elif kinds:
            chosen(filedialog.askopenfilename(parent=self, title=title, initialdir=start, filetypes=[
                (kinds[0], " ".join("*" + one for one in kinds[1])), (self.tr("all_files"), "*")]))
        else:
            chosen(filedialog.askdirectory(parent=self, title=title, initialdir=start))

    def choose_target(self):
        def chosen(path):
            self.target.set(path)
            self.save_settings()
            self.refresh()
            if self.mod and self.game:
                self.make_plan()
        self.choose(self.tr("target"), self.target.get() or linux.cards(), None, chosen)

    def install_tools(self):
        game = self.game
        self.work(lambda: self.package.install(game), lambda _: (self.refresh(), messagebox.showinfo("CarlNX Mod Manager", self.tr("tools_done"), parent=self)))

    # ---- adding

    def choose_archive(self):
        self.choose(self.tr("choose_archive"), None, (self.tr("archives"), mods.ARCHIVES + mods.SCRIPTS), self.open_mod)

    def choose_mod_folder(self):
        self.choose(self.tr("choose_folder"), None, None, self.open_mod)

    def open_mod(self, path):
        if self.busy:
            return
        if not self.game:
            messagebox.showwarning("CarlNX Mod Manager", self.tr("state_no_target"), parent=self)
            return

        def opened(mod):
            if self.mod:
                self.mod.close()
            self.mod, self.plan = mod, None
            self.make_plan()
        self.work(lambda: mods.Mod(path), opened)

    def make_plan(self, name=None, choices=None):
        mod, game = self.mod, self.game

        def job():
            self.commands = self.commands or mods.command_list()
            return mods.Plan(mod, game, name, choices, self.commands)

        def planned(plan):
            self.plan, self.choices = plan, choices or {}
            self.show_plan()
        self.work(job, planned)

    def show_plan(self):
        plan, row = self.plan, 0
        for child in self.preview.winfo_children():
            child.destroy()

        def put(widget, **more):
            nonlocal row
            widget.grid(row=row, column=0, sticky="ew", **{"padx": 8, "pady": 3, **more})
            row += 1

        def text(value, color=None, bold=False):
            put(ctk.CTkLabel(self.preview, text=value, justify="left", anchor="w", wraplength=840, font=ctk.CTkFont(weight="bold" if bold else "normal"),
                             **({"text_color": color} if color else {})))

        line = ctk.CTkFrame(self.preview, fg_color="transparent")
        ctk.CTkLabel(line, text=self.tr("name")).pack(side="left", padx=(0, 8))
        self.name = ctk.StringVar(value=plan.name)
        ctk.CTkEntry(line, textvariable=self.name, width=320).pack(side="left")
        put(line)
        for folder, options in plan.variants:
            line = ctk.CTkFrame(self.preview, fg_color="transparent")
            ctk.CTkLabel(line, text=self.tr("variant_in", folder=folder) if folder else self.tr("variant")).pack(side="left", padx=(0, 8))
            shown = {one or self.tr("variant_main"): one for one in options}
            menu = ctk.CTkOptionMenu(line, values=list(shown), command=lambda value, folder=folder, shown=shown:
                                     self.make_plan(self.name.get(), {**self.choices, folder: shown[value]}))
            menu.set(self.choices.get(folder, options[0]) or self.tr("variant_main"))
            menu.pack(side="left")
            put(line)
        for one, info in plan.infos.items():
            text("%s: %s" % (plan.placed[one].rsplit("/", 1)[-1], self.tr("verdict_" + info.verdict)),
                 AMBER if info.story and info.verdict == "works" else VERDICTS[info.verdict], True)
            if info.story:
                text(self.tr("story", variables=" ".join(info.story)), AMBER)
            for title, lines in (("stops", info.stops), ("notes", info.notes)):
                if lines:
                    text("%s\n%s" % (self.tr(title), "\n".join("   • " + line for line in lines[:12]) + ("\n   …" if len(lines) > 12 else "")))
        others = {plan.placed[one].rsplit("/", 1)[-1] for one, info in plan.infos.items() if info.other_keys}
        self.key_rows = KeyRows(self.preview, self.tr, plan.pads, plan.keys, plan.cheats, others)
        put(self.key_rows, padx=0)
        if not plan.placed:
            text(self.tr("nothing_works"), RED, True)
        for title, lines in ((self.tr("files"), sorted(plan.placed.values(), key=str.lower)),
                             (self.tr("left_out"), ["%s: %s" % (one, self.tr("left_" + why)) for one, why in plan.left.items()]),
                             (self.tr("readme"), plan.mod.readme().splitlines())):
            if lines:
                text(title + (" (%d)" % len(lines) if title != self.tr("readme") else ""), bold=True)
                box = ctk.CTkTextbox(self.preview, height=min(220, 24 + 18 * len(lines)), wrap="word")
                box.insert("1.0", "\n".join(lines))
                box.configure(state="disabled")
                put(box)
        self.install_button.configure(state="normal" if plan.placed else "disabled")

    def install_mod(self):
        if self.busy or not self.plan:
            return
        plan = self.plan
        try:
            self.key_rows.read(plan.pads, plan.keys, plan.cheats)
        except mods.ModError as problem:
            self.problem(problem)
            return
        if mods.clean_name(self.name.get(), True) != plan.name:  # the name is in the places
            values, name = (plan.pads, plan.keys, plan.cheats), self.name.get()

            def renamed(new):
                new.pads, new.keys, new.cheats = values
                self.plan = new
                self.show_plan()
                self.install_mod()
            self.work(lambda: mods.Plan(plan.mod, plan.game, name, self.choices, self.commands), renamed)
            return

        def checked(clashes):
            replace = []
            if any(info.story for info in plan.infos.values()) and not messagebox.askyesno(
                    "CarlNX Mod Manager", self.tr("story_ask", name=plan.name), icon="warning", default="no", parent=self):
                return
            if clashes:
                lines = ["%s (%s)" % (place, owner or self.tr("clash_own")) for place, owner in clashes.items()]
                answer = messagebox.askyesnocancel(self.tr("clash_title"), self.tr("clash", files="\n".join(lines[:15]) + ("\n…" if len(lines) > 15 else "")), parent=self)
                if answer is None:
                    return
                replace = list(clashes) if answer else []
            self.work(lambda: mods.install(plan, replace), installed)

        def installed(record):
            self.refresh()
            text = self.tr("done", name=record["name"])
            if not os.path.isfile(os.path.join(plan.game, "gta_sa.nro")):
                text += "\n\n" + self.tr("done_folder", folder=self.target.get())
            messagebox.showinfo("CarlNX Mod Manager", text, parent=self)
        self.work(plan.clashes, checked)

    # ---- the installed ones

    def show_mods(self):
        for child in self.mod_list.winfo_children():
            child.destroy()
        found = mods.records(self.game) if self.game else {}
        if not found:
            ctk.CTkLabel(self.mod_list, text=self.tr("no_mods")).grid(row=0, column=0, padx=8, pady=8)
        for row, (name, record) in enumerate(found.items()):
            switch = ctk.CTkSwitch(self.mod_list, text="", width=48, progress_color=GREEN)
            if not record.get("disabled"):
                switch.select()
            switch.configure(command=lambda name=name, switch=switch: self.change(name, on=bool(switch.get())))
            switch.grid(row=row, column=0, padx=(8, 0), pady=5)
            ctk.CTkLabel(self.mod_list, text=name, anchor="w", font=ctk.CTkFont(weight="bold")).grid(row=row, column=1, sticky="ew", padx=8)
            if record["folders"]:
                ctk.CTkLabel(self.mod_list, text=self.tr("priority")).grid(row=row, column=2, padx=4)
                value = ctk.StringVar(value=str(record["priority"]))
                entry = ctk.CTkEntry(self.mod_list, textvariable=value, width=52)
                entry.grid(row=row, column=3, padx=4)
                for event in ("<Return>", "<FocusOut>"):
                    entry.bind(event, lambda _, name=name, value=value, old=record["priority"]: self.set_priority(name, value, old))
            if any(record["keys"].values()) or record["cheats"] or any(record["pads"].values()):
                self.button(self.mod_list, self.tr("edit_keys"), lambda name=name: self.edit_keys(name), GREY, width=80).grid(row=row, column=4, padx=4)
            self.button(self.mod_list, self.tr("remove"), lambda name=name: self.remove(name), RED, width=80).grid(row=row, column=5, padx=(4, 8))

    def change(self, name, **what):
        game = self.game
        self.work(lambda: mods.set_mod(game, name, **what), lambda _: self.show_mods())

    def set_priority(self, name, value, old):
        text = value.get().strip()
        if text.isdigit() and int(text) != old:
            self.change(name, priority=int(text))
        elif not text.isdigit():
            value.set(str(old))

    def remove(self, name):
        if self.busy or not messagebox.askyesno("CarlNX Mod Manager", self.tr("remove_ask", name=name), parent=self):
            return
        game = self.game

        def removed(stay):
            self.refresh()
            if stay:
                messagebox.showinfo("CarlNX Mod Manager", self.tr("remove_stay", files="\n".join(stay[:20])), parent=self)
        self.work(lambda: mods.remove(game, name), removed)

    def edit_keys(self, name):
        game = self.game
        record = mods.records(game)[name]
        window = ctk.CTkToplevel(self)
        window.title(name)
        window.geometry("720x520")
        window.transient(self)
        window.after(150, window.lift)
        inner = ctk.CTkScrollableFrame(window)
        inner.pack(fill="both", expand=True, padx=10, pady=10)
        rows = KeyRows(inner, self.tr, record["pads"], record["keys"], record["cheats"])
        rows.pack(fill="both", expand=True)

        def save():
            try:
                rows.read(record["pads"], record["keys"], record["cheats"])
                mods.set_keys(game, record, record["pads"], record["keys"], record["cheats"])
            except (mods.ModError, OSError) as problem:
                self.problem(problem)
                return
            window.destroy()
        self.button(window, self.tr("save"), save).pack(pady=(0, 10))

    def show_log(self):
        bad, whole = mods.log_lines(self.game) if self.game else ([], "")
        text = self.tr("log_none")
        if whole:
            text = "%s\n\n%s\n\n%s\n\n%s" % (self.tr("log_bad"), "\n".join(bad) or self.tr("log_good"), self.tr("log_all"), whole)
        self.log.configure(state="normal")
        self.log.delete("1.0", "end")
        self.log.insert("1.0", text)
        self.log.configure(state="disabled")


def self_test():
    """For the built program: everything it needs is in it, and the window opens"""
    assert mods.CHECK.Port().commands and mods.find_package() and read_json(os.path.join(mods.ROOT, "checked.json"), {})["carlnx"]
    assert os.path.isfile(mods.CHECK.STORY_VARIABLES)
    window = App()
    window.update()
    assert window.package
    window.destroy()


if __name__ == "__main__":
    linux.find_certificates()
    ctk.set_appearance_mode("dark")
    if sys.argv[1:] == ["--self-test"]:
        self_test()
    else:
        App(sys.argv[1] if len(sys.argv) > 1 else None).mainloop()
    # Not sys.exit(): checked_list()'s thread may still be in OpenSSL, which crashes when it's taken down meanwhile
    os._exit(0)
