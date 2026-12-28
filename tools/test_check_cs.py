#!/usr/bin/env python3
"""tools/test_check_cs.py: tries tools/check-cs.py on small scripts, with a small library of its own"""
import json, os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TESTS = os.path.join(os.path.dirname(HERE), "Carlnx-CLEO5/carlnx/tests")
LIST = {"input": [{"type": "arguments"}]}


def command(number, name, count, **more):
    return dict({"id": number, "name": name, "num_params": count}, **more)


LIBRARY = {"extensions": [
    {"name": "CLEO+", "commands": [command("0E01", "CREATE_OBJECT_NO_SAVE", 1), command("0A8D", "WRONG_ONE", 1)]},
    {"name": "default", "commands": [
        command("0001", "WAIT", 1), command("0002", "GOTO", 1), command("004D", "GOTO_IF_FALSE", 1), command("0050", "GOSUB", 1),
        command("0051", "RETURN", 0), command("00D6", "IF", 1),
        command("0004", "SET_VAR_INT", 2, input=[{}, {}]), command("0038", "IS_INT_VAR_EQUAL_TO_NUMBER", 2, input=[{}, {}]),
        command("010B", "STORE_SCORE", 2, input=[{}], output=[{}]), command("0736", "IS_PS2_KEYBOARD_KEY_JUST_PRESSED", 1, input=[{}]),
        command("0125", "ADD_CHAR_TO_GANG", 1, attrs={"is_unsupported": True})]},
    {"name": "CLEO", "commands": [
        command("0A8C", "WRITE_MEMORY", 4), command("0A8D", "READ_MEMORY", 4), command("0A93", "TERMINATE_THIS_CUSTOM_SCRIPT", 0),
        command("0AA2", "LOAD_DYNAMIC_LIBRARY", 2), command("0AA5", "CALL_FUNCTION", 4, **LIST), command("0AA6", "CALL_METHOD", 5, **LIST),
        command("0AAC", "LOAD_AUDIO_STREAM", 2)]},
]}
IF = "00D6: 0\n004D: @end\n"
# script, exit code, what the answer has
CASES = [
    # gravity, the script space and a function that are known; behind a gosub and a label; data that isn't reached
    ("0050: @sub\n0A93:\n0E01: 5\n:sub\n0A8D: 0x863984 4 0 0@\n0A8D: 0xA49960 4 0 0@\n0AA5: 0x4385B0 0 0 end\n0051:\n", 0, "Should work: 6 commands"),
    ("0A8D: 0@ 4 0 1@\n0A93:\n", 0, "1 uses of the PC game's memory"),
    (IF + "0A8D: 0x123456 4 0 0@\n0A8D: 0x123456 4 0 0@\n:end\n0A93:\n", 1, "0x123456 of the PC game isn't known here (at 14, 34)"),
    (IF + "0E01: 5\n:end\n0A93:\n", 1, "0E01 create_object_no_save: from the PC plugin CLEO+"),
    (IF + "0125: 5\n:end\n0A93:\n", 1, "the game itself doesn't have it"),
    (IF + "0AA5: 0x401000 0 0 end\n:end\n0A93:\n", 1, "function 0x401000 isn't known here"),
    (IF + "0AA6: 0x401000 5 0 0 end\n:end\n0A93:\n", 1, "May stop"),
    (IF + "0777: 5\n:end\n0A93:\n", 1, "0777 isn't a command that Sanny Builder knows"),
    ("0001: 0\n0050: @sub\n0A93:\n:sub\n0E01: 5\n0051:\n", 1, "Can't work: it stops at its start"),
    ("0002: -5000\n", 1, "it jumps out of the script"),
    ('0AA2: "a.dll" 0@\n0AAC: "a.mp3" 0@\n0A8C: 0x619626 1 60 0\n0A93:\n', 0, "It goes on without these"),
    # the story's variables, by their byte: $37 has whether you have the casino's keycard. Set, a command's result, inside a text of 8
    ("0004: $148 5\n0A93:\n", 1, "stays in the save:\n    $37 (at 0)\n  Should work"),
    ("010B: 0 $148\n0A93:\n", 1, "    $37 (at 0)"),
    ("010B: 0 $144s\n0A93:\n", 1, "    $37 (at 0)"),
    ("0038: $148 5\n010B: $148 0@\n0A93:\n", 0, "  Should work: 3 commands"),  # only read
    ("0004: $1636 1\n0A93:\n", 0, "  Should work: 2 commands"),  # $409, "on a mission", which mods set on purpose
    ("0736: 0@\n0A93:\n", 0, "0736 is_ps2_keyboard_key_just_pressed: always no here"),
]

with tempfile.TemporaryDirectory() as folder:
    library, text, script = (os.path.join(folder, name) for name in ("sa.json", "test.txt", "test.cs"))

    def answer(path):
        run = subprocess.run([sys.executable, HERE + "/check-cs.py", "--library", library, path], capture_output=True, text=True)
        assert not run.stderr, run.stderr
        return run.returncode, run.stdout

    with open(library, "w") as file:
        json.dump(LIBRARY, file)
    for source, code, part in CASES:
        with open(text, "w") as file:
            file.write(source)
        subprocess.run([sys.executable, TESTS + "/asm.py", text, script], check=True)
        got = answer(script)
        assert got[0] == code and part in got[1], (source, part, got)
    with open(script, "wb") as file:
        file.write(b"\x01")  # cut off
    assert answer(script)[0] == 1
    assert "programs for a PC" in answer(os.path.join(folder, "mod.asi"))[1]
print("check-cs: all good")
