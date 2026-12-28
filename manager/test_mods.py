#!/usr/bin/env python3
"""manager/test_mods.py: imports small made-up mods into an empty folder, and takes them out again"""
import hashlib, json, os, stat, subprocess, sys, tempfile, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import linux, mods

ASM = os.path.join(mods.ROOT, "Carlnx-CLEO5", "carlnx", "tests", "asm.py")


def command(number, name, count):
    return {"id": number, "name": name, "num_params": count}


LIBRARY = {"extensions": [{"name": "default", "commands": [command("0001", "WAIT", 1), command("00E1", "IS_BUTTON_PRESSED", 2),
           command("0A8D", "READ_MEMORY", 4), dict(command("0004", "SET_VAR_INT", 2), input=[{}, {}])]}, {"name": "CLEO", "commands": [
           command("0A93", "TERMINATE_THIS_CUSTOM_SCRIPT", 0), command("0A99", "SET_CURRENT_DIRECTORY", 1), command("0AAC", "LOAD_AUDIO_STREAM", 2),
           command("0AB0", "IS_KEY_PRESSED", 1), command("0ADC", "TEST_CHEAT", 1), command("0AF0", "READ_INT_FROM_INI_FILE", 4)]}]}

with tempfile.TemporaryDirectory() as folder:
    def assembled(text):
        source, script = os.path.join(folder, "a.txt"), os.path.join(folder, "a.cs")
        with open(source, "w") as file:
            file.write(text)
        subprocess.run([sys.executable, ASM, source, script], check=True)
        with open(script, "rb") as file:
            return file.read()

    def archive(name, files, link=None):
        path = os.path.join(folder, name)
        with zipfile.ZipFile(path, "w") as out:
            for one, data in files.items():
                out.writestr(one, data)
            if link:
                entry = zipfile.ZipInfo(link)
                entry.external_attr = (stat.S_IFLNK | 0o777) << 16
                out.writestr(entry, "/etc/passwd")
        return path

    def tree(root):
        found = {}
        for current, folders, names in os.walk(root):
            for one in folders:
                found[os.path.relpath(os.path.join(current, one), root).replace(os.sep, "/")] = None
            for one in names:
                full = os.path.join(current, one)
                with open(full, "rb") as file:
                    found[os.path.relpath(full, root).replace(os.sep, "/")] = file.read()
        return found

    def lower(files):  # Windows and SD cards take a name in any case, and may show it in another
        return {name.lower(): data for name, data in files.items()}

    def fails(key, call, *arguments, **more):
        try:
            call(*arguments, **more)
        except mods.ModError as problem:
            assert problem.key == key, problem
        else:
            raise AssertionError("no " + key)

    def places(files, name="X", **more):
        with mods.Mod(archive(name + ".zip", files)) as mod:
            plan = mods.Plan(mod, game, commands=commands, **more)
            return plan.placed, plan.left

    with open(os.path.join(folder, "sa.json"), "w") as file:
        json.dump(LIBRARY, file)
    commands = mods.CHECK.library(os.path.join(folder, "sa.json"))
    game = os.path.join(folder, "card", "switch", "CarlNX")
    os.makedirs(os.path.join(game, "user"))
    os.makedirs(os.path.join(game, "modloader"))
    ini = b"[Folder.Config]\r\nProfile = Default ; mine\r\n\r\n[Profiles.Default.Priority]\r\n;MyMod=50\r\nOther=60\r\n\r\n[Profiles.Default.IgnoreMods]\r\n_ignore\r\n"
    with open(os.path.join(game, "modloader", "modloader.ini"), "wb") as file:
        file.write(ini)
    empty = tree(game)
    assert mods.game_folder(os.path.join(folder, "card")) == game and mods.game_folder(game) == game

    # ---- where files go
    busker = assembled('0AB0: 191\n0AB0: 32\n0ADC: "PLAY"\n0AAC: "modloader\\Busker\\music\\1.mp3" 0@\n0AF0: "cleo\\BUSKER.INI" "a" "b" 0@\n0A93:\n')
    placed, left = places({
        "Busker v2/Busker/Busker.cs": busker, "Busker v2/Busker/busker.ini": "[a]\nb=1", "Busker v2/Busker/busker.fxt": "KEY Text",
        "Busker v2/Busker/music/1.mp3": "sound", "Busker v2/Busker/skin.dff": "model", "Busker v2/Busker/skin.txd": "texture",
        "Busker v2/Busker/helper.asi": "MZ", "Busker v2/Busker/helper.ini": "x", "Busker v2/Busker/shot.png": "picture"})
    start = "Busker v2/Busker/"
    assert placed == {start + "Busker.cs": "cleo/Busker.cs", start + "busker.ini": "cleo/busker.ini", start + "busker.fxt": "cleo/cleo_text/busker.fxt",
                      start + "music/1.mp3": "modloader/Busker/music/1.mp3", start + "skin.dff": "modloader/X/skin.dff",
                      start + "skin.txd": "modloader/X/skin.txd"}, placed
    assert left == {start + "helper.asi": "program", start + "helper.ini": "program", start + "shot.png": "document"}, left
    placed, left = places({"A/modloader/Car/CLEO/a.cs": busker, "A/modloader/Car/CLEO/A/b.txt": "x", "A/modloader/Car/CLEO/CLEO_TEXT/B.fxt": "x", "A/modloader/Car/data/handling.cfg": "x",
                           "A/modloader/modloader.ini": "x", "A/readme.txt": "x"})
    assert placed["A/modloader/Car/CLEO/a.cs"] == "cleo/a.cs" and placed["A/modloader/Car/CLEO/A/b.txt"] == "cleo/A/b.txt"
    assert placed["A/modloader/Car/CLEO/CLEO_TEXT/B.fxt"] == "cleo/cleo_text/B.fxt"
    assert placed["A/modloader/Car/data/handling.cfg"] == "modloader/Car/data/handling.cfg"
    placed, left = places({"gta3.img/a.txd": "x", "data/handling.cfg": "x"})
    assert set(placed.values()) == {"modloader/X/gta3.img/a.txd", "modloader/X/data/handling.cfg"}
    placed, left = places({"car.dff": "x", "handling.txt": "INFERNUS ..."})  # Mod Loader reads these lines
    assert len(placed) == 2 and places({"only.txt": "x"})[0] == {} and places({"a.asi": "MZ", "a.ini": "x"})[0] == {}
    # what a script finds without a folder is in the game's; one that changes folders is followed only as far as the cleo folder
    placed, left = places({"a.cs": assembled('0AF0: "mine.ini" "a" "b" 0@\n0AF0: "stream.ini" "a" "b" 0@\n0A93:\n'), "mine.ini": "x", "stream.ini": "x"})
    assert placed == {"a.cs": "cleo/a.cs", "mine.ini": "mine.ini", "stream.ini": "cleo/stream.ini"}, placed
    placed, left = places({"a.cs": assembled('0A99: "cleo\\Tool\\Maps"\n0AF0: "mine.ini" "a" "b" 0@\n0A93:\n'), "mine.ini": "x", "Tool/Maps/1.ipl": "x"})
    assert placed == {"a.cs": "cleo/a.cs", "mine.ini": "cleo/mine.ini", "Tool/Maps/1.ipl": "cleo/Tool/Maps/1.ipl"}, placed
    # nothing of the game's, the player's or this program's
    placed, left = places({"cleo/a.cs": busker, "cleo/keys.ini": "x", "cleo/keys/b.ini": "x", "cleo/cleo_saves/cs1.sav": "x"})
    assert list(placed) == ["cleo/a.cs"] and set(left.values()) == {"settings"}
    for bad in ("user/GTASAsf1.b", "cleo/../user/a.ini", "gta_sa.nro", "update/a.txd", "a/b.asi", "modloader/.installed/a.json"):
        assert not mods.allowed(bad), bad

    # ---- the story's variables ($37 and $13, by their byte)
    story = mods.ScriptInfo(assembled("0004: $148 5\n0004: $52 0\n0AAC: \"a.mp3\" 0@\n0A93:\n"), commands, mods.CHECK.Port())
    assert (story.verdict, story.story, len(story.notes)) == ("works", ["$13", "$37"], 1), (story.story, story.notes)
    assert not mods.ScriptInfo(busker, commands, mods.CHECK.Port()).story

    # ---- archives
    fails("archive_unsafe", mods.Mod, archive("bad.zip", {"../../evil.cs": "x"}))
    fails("archive_unsafe", mods.Mod, archive("bad.zip", {"..\\evil.cs": "x"}))
    fails("archive_unsafe", mods.Mod, archive("bad.zip", {"C:/evil.cs": "x"}))
    fails("archive_unsafe", mods.Mod, archive("bad.zip", {"a.cs": "x"}, link="link"))
    with open(os.path.join(folder, "bad.zip"), "wb") as file:
        file.write(b"PK\3\4 not a zip")
    fails("archive_bad", mods.Mod, os.path.join(folder, "bad.zip"))
    fails("archive_unknown", mods.Mod, os.path.join(folder, "sa.json"))
    fails("name_bad", places, {"cleo/a?.cs": busker})
    assert mods.clean_name("pengamen-remake_1793712964_274732.zip") == "pengamen-remake" and mods.clean_name(";=[.zip") == "___"

    # ---- variants
    both = {"Car/Red/car.txd": "red", "Car/Blue/car.txd": "blue", "Car/Red/car.dff": "same", "Car/Blue/car.dff": "same", "Car/readme.txt": "x"}
    with mods.Mod(archive("Car.zip", both)) as mod:
        plan = mods.Plan(mod, game, commands=commands)
        assert plan.variants == [("Car", ["Blue", "Red"])] and "Car/Blue/car.txd" in plan.placed and plan.left["Car/Red/car.txd"] == "variant"
        plan = mods.Plan(mod, game, choices={"Car": "Red"}, commands=commands)
        assert "Car/Red/car.txd" in plan.placed and "Car/Blue/car.dff" not in plan.placed
    with mods.Mod(archive("Car.zip", {"car.txd": "1", "other.txd": "2", "Optional/car.txd": "3"})) as mod:
        plan = mods.Plan(mod, game, commands=commands)
        assert plan.variants == [("", ["", "Optional"])] and set(plan.placed) == {"car.txd", "other.txd"}
        assert set(mods.Plan(mod, game, choices={"": "Optional"}, commands=commands).placed) == {"other.txd", "Optional/car.txd"}

    # ---- keys and the verdict
    files = {"Busker.cs": busker, "music/1.mp3": "sound", "skin.dff": "model"}
    with mods.Mod(archive("Busker_1793712964_274732.zip", files)) as mod:
        plan = mods.Plan(mod, game, commands=commands)
        assert plan.keys == {"Busker.cs": {"0xBF": "MINUS+UP", "SPACE": "B"}} and plan.cheats == {"PLAY": "MINUS+RIGHT"}, (plan.keys, plan.cheats)
        info = plan.infos["Busker.cs"]
        assert info.verdict == "works" and len(info.notes) == 1 and "don't play" in info.notes[0]
        without = mods.Plan(mod, game)  # offline
        assert without.infos["Busker.cs"].verdict == "unchecked" and without.placed == plan.placed, without.placed

        # ---- in and out again
        plan.cheats["PLAY"] = "zl + zr"
        record = mods.install(plan)
        now = tree(game)
        assert now["cleo/Busker.cs"] == busker and now["modloader/Busker/music/1.mp3"] == b"sound" and now["modloader/Busker/skin.dff"] == b"model"
        for one, place in plan.placed.items():
            assert record["files"][place] == mods.sha256(mod.path(one)) == hashlib.sha256(now[place]).hexdigest()
        text = now["cleo/keys/Busker.ini"].decode()
        assert "[Busker.cs]\r\n0xBF = MINUS+UP\r\nSPACE = B\r\n" in text and "[Cheats]\r\nPLAY = ZL+ZR\r\n" in text
        assert mods.Plan(mod, game, name="Second", commands=commands).keys["Busker.cs"]["0xBF"] == "MINUS+RIGHT"  # the first is taken

        mods.set_mod(game, "Busker", on=False)
        now = tree(game)
        assert "cleo/Busker.cs" not in now and now["cleo/.off/Busker.cs"] == busker
        assert b"Other=60\r\nBusker=0\r\n" in now["modloader/modloader.ini"] and b"; mine" in now["modloader/modloader.ini"]
        mods.set_mod(game, "Busker", priority=70)
        assert b"Busker=0" in tree(game)["modloader/modloader.ini"]
        mods.set_mod(game, "Busker", on=True)
        now = tree(game)
        assert now["cleo/Busker.cs"] == busker and b"Busker=70" in now["modloader/modloader.ini"]
        mods.set_mod(game, "Busker", on=False)
        assert mods.remove(game, "busker") == [] and tree(game) == empty, set(tree(game)) ^ set(empty)

        mods.install(plan)
        mods.install(plan)  # an update
        assert len(mods.records(game)) == 1 and mods.remove(game, "Busker") == [] and tree(game) == empty

        # a script's settings that the player changed stay
        mods.install(plan)
        with open(os.path.join(game, "modloader/Busker/skin.dff"), "w") as file:
            file.write("changed")
        assert mods.remove(game, "Busker") == ["modloader/Busker/skin.dff"]
        os.remove(os.path.join(game, "modloader/Busker/skin.dff"))
        os.rmdir(os.path.join(game, "modloader/Busker"))
        assert tree(game) == empty

        # an install that fails halfway leaves nothing
        def full(done, count):
            raise OSError("no space")
        try:
            mods.install(plan, progress=full)
        except OSError:
            pass
        assert tree(game) == empty

        # ---- the same places: the player's own file, then another mod's
        os.makedirs(os.path.join(game, "cleo"))
        with open(os.path.join(game, "cleo", "BUSKER.CS"), "w") as file:
            file.write("the player's")
        own = lower(tree(game))
        plan = mods.Plan(mod, game, commands=commands)
        assert plan.clashes() == {"cleo/Busker.cs": ""}
        mods.install(plan)
        assert lower(tree(game))["cleo/busker.cs"] == b"the player's"
        mods.remove(game, "Busker")
        assert lower(tree(game)) == own
        mods.install(plan, replace=["cleo/Busker.cs"])
        mods.install(mods.Plan(mod, game, commands=commands))  # an update keeps that choice
        assert lower(tree(game))["cleo/busker.cs"] == busker and mods.remove(game, "Busker") == [] and lower(tree(game)) == own
        os.remove(os.path.join(game, "cleo", "BUSKER.CS"))
        os.rmdir(os.path.join(game, "cleo"))

        with mods.Mod(archive("Other.zip", {"Busker.cs": assembled("0A93:\n")})) as other:
            for first, second in (("Busker", "Other"), ("Other", "Busker")):
                mods.install(plan)
                also = mods.Plan(other, game, commands=commands)
                assert also.clashes() == {"cleo/Busker.cs": "Busker"}
                mods.install(also, replace=["cleo/Busker.cs"])
                mods.remove(game, first)
                left = tree(game)
                assert (left["cleo/Busker.cs"] == busker) == (second == "Busker"), first
                mods.remove(game, second)
                assert tree(game) == empty, (first, set(tree(game)) ^ set(empty))
            # the same file in two mods goes with the last of them
            mods.install(plan)
            mods.install(mods.Plan(mod, game, name="Twin", commands=commands))
            mods.remove(game, "Busker")
            assert tree(game)["cleo/Busker.cs"] == busker
            mods.remove(game, "Twin")
            assert tree(game) == empty

    # ---- Linux: other programs get their own libraries back, and the two file windows' commands
    kept, sys.frozen = dict(os.environ), True
    os.environ.update(LD_LIBRARY_PATH="/program", LD_LIBRARY_PATH_ORIG="/before")
    assert os.name == "nt" or (linux.outside()["LD_LIBRARY_PATH"] == "/before" and "LD_LIBRARY_PATH_ORIG" not in linux.outside())
    del os.environ["LD_LIBRARY_PATH_ORIG"], sys.frozen
    assert linux.outside()["LD_LIBRARY_PATH"] == "/program"
    os.environ.clear()
    os.environ.update(kept)
    start = os.path.join(folder, "")
    assert linux.chooser_command("/usr/bin/kdialog", "T", folder, ("Mods", (".zip", ".cs")))[3:] == ["--getopenfilename", start, "Mods (*.zip *.ZIP *.cs *.CS)"]
    assert linux.chooser_command("/usr/bin/zenity", "T", folder)[1:] == ["--file-selection", "--title=T", "--filename=" + start, "--directory"]
    if os.name != "nt":
        assert linux.choose(["printf", "%s\n", "/a b/ü"]) == "/a b/ü" and linux.choose(["false"]) == ""

    # ---- the three tools
    def package(files, **more):
        listed = [{"path": path, "sha256": hashlib.sha256(data).hexdigest()} for path, data in files.items()]
        manifest = dict({"schema_version": 2, "version": "1.0.0", "files": listed}, **more)
        return mods.Package(archive("CarlNX-Mods_v1.0.0.zip", {**{"CarlNX-Mods_v1.0.0/" + path: data for path, data in files.items()},
                                                              "CarlNX-Mods_v1.0.0/carlnx_mods.json": json.dumps(manifest)}))

    files = {"switch/CarlNX-ASI/CarlNX-ASI.nro": b"loader", "switch/CarlNX/cleo.asi": b"cleo", "switch/CarlNX/modloader/modloader.ini": b"new"}
    tools = package(files)
    assert tools.state(game) == "none"
    tools.install(game)
    assert tools.state(game) == "same" and tree(game)["modloader/modloader.ini"] == ini
    with open(os.path.join(game, "..", "CarlNX-ASI", "CarlNX-ASI.nro"), "rb") as file:
        assert file.read() == b"loader"
    fails("package_bad", package, {"switch/CarlNX/user/settings.ini": b"x"})
    fails("package_other_game", package(files, game={"gta_sa.nro": "0" * 64}).install, game)

    checked = {"carlnx": [{"version": "v0.8.1", "mods": "1.0.0", "gta_sa.nro": hashlib.sha256(b"game").hexdigest(),
                           "gta_sa.elf.symbols.txt": hashlib.sha256(b"names").hexdigest()}]}
    states = []
    for name, data in (("", b""), ("gta_sa.nro", b"game"), ("gta_sa.elf.symbols.txt", b"others"), ("gta_sa.elf.symbols.txt", b"names"), ("gta_sa.nro", b"newer")):
        if name:
            with open(os.path.join(game, name), "wb") as file:
                file.write(data)
        states.append(mods.game_state(game, checked, "1.0.0")[0])
        if states[-1] == "checked":
            assert mods.game_state(game, checked, "0.9.9") == ("mods_too_old", "v0.8.1")
    assert states == ["no_game", "no_symbols", "wrong_symbols", "checked", "not_checked"], states
print("mods: all good")
