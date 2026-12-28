#!/usr/bin/env python3
"""tools/check-cs.py <script.cs>...: what in a CLEO script this port can't do, before it goes to the console

It follows the script from its start through every jump, and knows the port's commands and PC addresses from CLEO's own
source here. The commands' names and arguments are from Sanny Builder's library, which it downloads once to
~/.cache/carlnx-check-cs/sa.json. --library <sa.json> takes another copy, and --all lists every place.
story_vars.json has the variables that the game's own scripts share: a mod that writes them can change the story.

Exit code: 0 nothing found, 1 something found, 2 the check itself failed.
"""
import argparse, glob, json, os, re, struct, sys, urllib.request

LIBRARY = "https://raw.githubusercontent.com/sannybuilder/library/master/sa/sa.json"
SOURCE = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Carlnx-CLEO5/carlnx/src")
# For commands that several plugins have: these share numbers with others, so they come last
OTHERS = ["CLEO+", "NewOpcodes", "clipboard", "Sphere", "imgui", "SAMPFUNCS"]
# What the source gives as sizeof(...)
SIZES = {"CCheat::m_CheatString": 32, "CCheat::m_aCheatsActive": 112, "CStats::StatTypesInt": 900,
         "CStats::StatTypesFloat": 400, "HudColour.value": 64, "aWeaponInfo": 80 * 112}
CHANGES = re.compile(r"(c?set|add|sub|mult|div|abs)_.*var|(set|clear)_bit")
GAME_SCRIPT = (0xA49960, 200000 + 69000)  # main.scm and the mission: engine.cpp gives it to scripts

INT, STOP, STORY = (1, 4, 5), "stop", "story"  # argument types with a whole number; the kinds of finding that suspend a script or change the story
STORY_VARIABLES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "story_vars.json")  # by story-vars.py
ON_PURPOSE = {2, 3, 11, 409}  # the player, their actor and group, and "on a mission": mods set these as they should


def library(path):
    """{number: (extension, name, arguments, whether they are a list that ends with 0, whether the game lacks it, the arguments it writes)}"""
    if not path:
        path = os.path.join(os.environ.get("XDG_CACHE_HOME") or os.path.expanduser("~/.cache"), "carlnx-check-cs", "sa.json")
        if not os.path.exists(path):
            print("downloading", LIBRARY, file=sys.stderr)
            with urllib.request.urlopen(LIBRARY, timeout=60) as answer:
                data = answer.read()
            json.loads(data)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path + ".new", "wb") as file:
                file.write(data)
            os.replace(path + ".new", path)
    with open(path, encoding="utf-8") as file:
        extensions = json.load(file)["extensions"]
    extensions.sort(key=lambda one: OTHERS.index(one["name"]) if one["name"] in OTHERS else -1)
    commands = {}
    for extension in extensions:
        for one in extension["commands"]:
            lists = any(a.get("type") == "arguments" for a in one.get("input", []) + one.get("output", []))
            missing = bool(one.get("attrs", {}).get("is_unsupported"))
            name, first = one["name"].lower(), len(one.get("input", []))
            written = set() if lists else set(range(first, first + len(one.get("output", []))))
            if CHANGES.match(name):  # its first argument is what it changes
                written.add(0)
            commands.setdefault(int(one["id"], 16) & 0x7FFF, (extension["name"], name, one["num_params"], lists, missing, written))
    return commands


def variables(argument):
    """The numbers of the global variables that an argument is"""
    kind, value = argument
    if kind == 2:
        return [int.from_bytes(value, "little") // 4]
    if kind in (10, 16):  # texts of 8 and 16
        first = int.from_bytes(value, "little") // 4
        return range(first, first + (2 if kind == 10 else 4))
    if kind in (7, 12, 18):  # a list of numbers, or of those texts
        first, _, count, _ = struct.unpack("<HHBB", value)
        return range(first // 4, first // 4 + count * {7: 1, 12: 2, 18: 4}[kind])
    return []


class Port:
    """What CLEO for CarlNX has, read from its source"""

    def __init__(self, folder=SOURCE):
        text = {os.path.basename(f): open(f, encoding="utf-8").read() for f in glob.glob(folder + "/*.cpp")}
        if "pc.cpp" not in text:
            raise ValueError("CLEO's source isn't in " + folder)
        pc = text["pc.cpp"]
        self.commands = {int(n, 16) for t in text.values() for n in re.findall(r"\{0x([0-9A-F]{4}), ", t)}
        self.refused = {int(n, 16) for n in re.findall(r"\{0x([0-9A-F]{4}), method\}", pc)}
        self.silent = {int(n, 16) for n in re.findall(r"\{0x([0-9A-F]{4}), (?:no_stream|ignore<\d+>)\}", pc)}
        self.memory = [GAME_SCRIPT]
        for at, size in re.findall(r"\{(0x[0-9a-f]{6}), [^\n]*?, (\d+|sizeof\([^)]*\))\},", pc):
            self.memory.append((int(at, 16), int(size) if size.isdigit() else SIZES[size[7:-1]]))
        names = {name: int(at, 16) for name, at in re.findall(r"\b([A-Z_]+) = (0x[0-9a-f]{6})\b", pc)}
        self.memory.append((names["WATER"], 16))
        self.code = []  # bytes of the PC game's program: changing one with a text does nothing here
        for at, size, what in re.findall(r"\{(\w+), (\d+), \{[^}]*\}, (NULL|\"[^\"]*\")\}", pc):
            self.code.append((names[at] if at in names else int(at, 16), int(size), None if what == "NULL" else what[1:-1]))
        self.functions = {int(n, 16) for n in re.findall(r"function == (0x[0-9a-f]{6})|\{(0x[0-9a-f]{6}), CCheat::", pc) for n in n if n}

    def knows(self, at, size):
        return any(first <= at and at + size <= first + length for first, length, *_ in self.memory + self.code)


class Script:
    """The commands that can be reached: {position: (number, arguments)}, each argument (type, value)"""

    def __init__(self, data, commands):
        self.data, self.commands, self.found, self.broken = data, commands, {}, {}
        self.next = {}
        waiting = [0]
        while waiting:
            at = waiting.pop()
            while at not in self.found and at not in self.broken:
                try:
                    number, arguments, end = self.read(at)
                except (ValueError, IndexError, struct.error) as problem:
                    self.broken[at] = str(problem) if isinstance(problem, ValueError) else "the script ends in the middle of a command"
                    break
                self.found[at], self.next[at] = (number, arguments), end
                waiting += self.jumps(number, arguments)
                if self.ends(number):
                    break
                at = end

    def argument(self, at):
        kind, at = self.data[at], at + 1
        if kind == 14:
            size = self.data[at]
            if at + 1 + size > len(self.data):
                raise IndexError
            return (kind, self.data[at + 1:at + 1 + size].decode("latin-1")), at + 1 + size
        size = {0: 0, 1: 4, 2: 2, 3: 2, 4: 1, 5: 2, 6: 4, 7: 6, 8: 6, 9: 8, 10: 2, 11: 2, 12: 6, 13: 6, 15: 16, 16: 2, 17: 2, 18: 6, 19: 6}.get(kind)
        if size is None:
            raise ValueError("there is no command here that can be read: a mistake in the script, or it's packed")
        raw = self.data[at:at + size]
        if len(raw) < size:
            raise IndexError
        if kind in INT:
            return (kind, int.from_bytes(raw, "little", signed=True)), at + size
        return (kind, raw.split(b"\0")[0].decode("latin-1") if kind in (9, 15) else raw), at + size

    def read(self, at):
        if not 0 <= at < len(self.data):
            raise ValueError("it jumps out of the script")
        number = struct.unpack_from("<H", self.data, at)[0] & 0x7FFF
        if number not in self.commands:
            raise ValueError("%04X isn't a command that Sanny Builder knows" % number)
        count, lists = self.commands[number][2:4]
        arguments, at = [], at + 2
        while lists or len(arguments) < count:
            one, at = self.argument(at)
            if one[0] == 0:
                if lists:
                    break
                raise ValueError("%04X has too few arguments" % number)
            arguments.append(one)
        return number, arguments, at

    @staticmethod
    def jumps(number, arguments):
        labels = [-value for kind, value in arguments if kind in INT and value < 0]
        first = labels[:1] if arguments and arguments[0][0] in INT and arguments[0][1] < 0 else []
        if number in (0x0002, 0x004C, 0x004D, 0x004F, 0x0050, 0x0AA0, 0x0AB1):  # goto, if, new script, gosub, cleo_call
            return first
        return [one for one in labels if one > 16] if number in (0x0871, 0x0872) else []  # a switch, whose numbers may be negative

    @staticmethod
    def ends(number):  # goto, return, end of the script, cleo_return
        return number in (0x0002, 0x004E, 0x0051, 0x0A93, 0x0AB2, 0x2002, 0x2003)

    def always(self):
        """Where it gets to in any case: from the start to the first condition"""
        at, back, seen = 0, [], set()
        while at in self.found or at in self.broken:
            if at in seen:
                break
            seen.add(at)
            if at in self.broken:
                break
            number, arguments = self.found[at]
            to = self.jumps(number, arguments)
            if number in (0x0002, 0x0050) and to:
                if number == 0x0050:
                    back.append(self.next[at])
                at = to[0]
            elif number == 0x0051 and back:
                at = back.pop()
            elif self.ends(number) or number in (0x004C, 0x004D, 0x0871, 0x0AA0, 0x0AB1):
                break
            else:
                at = self.next[at]
        return seen


def check(script, port):
    """[(position, STOP, STORY or "note", text)], and how many memory addresses can't be known from here"""
    found, unknown = [], 0
    with open(STORY_VARIABLES) as file:
        story = set(json.load(file)) - ON_PURPOSE
    for at, why in script.broken.items():
        found.append((at, STOP, why))
    for at, (number, arguments) in script.found.items():
        extension, name, _, _, missing, written = script.commands[number]
        for i in written:
            for variable in variables(arguments[i]) if i < len(arguments) else ():
                if variable in story:
                    found.append((at, STORY, "$%d" % variable))
        command = "%04X %s" % (number, name)
        number_of = lambda i: arguments[i][1] if i < len(arguments) and arguments[i][0] in INT else None
        if number in port.refused:
            found.append((at, STOP, command + ": calls a function of the PC game's objects"))
        elif number in port.silent:
            found.append((at, "note", "its own sounds (audio streams) don't play"))
        elif number not in port.commands and number >= 0x0A8C:
            found.append((at, STOP, command + (": this port doesn't have it" if extension not in OTHERS else ": from the PC plugin " + extension)))
        elif number not in port.commands and missing:
            found.append((at, STOP, command + ": the game itself doesn't have it"))
        elif number in (0x0A8C, 0x0A8D):  # write_memory, read_memory
            address, size = number_of(0), number_of(1)
            if address is None:
                unknown += 1
                continue
            address &= 0xFFFFFFFF
            if not port.knows(address, size if size and size > 0 else 1):
                found.append((at, STOP, "%s: 0x%X of the PC game isn't known here" % (command, address)))
            elif number == 0x0A8C:
                for first, length, what in port.code:
                    if what and first <= address < first + length:
                        found.append((at, "note", "changing %s does nothing here" % what))
        elif number in (0x0AA5, 0x0AA7):  # call_function
            function = number_of(0)
            if function is None:
                unknown += 1
            elif function not in port.functions:
                found.append((at, STOP, "%s: the PC game's function 0x%X isn't known here" % (command, function & 0xFFFFFFFF)))
        elif number == 0x0736:
            found.append((at, "note", "%s: always no here. Scripts that take it for \"does this object exist\" never delete their objects" % command))
        elif number == 0x0AA2 and arguments and isinstance(arguments[0][1], str) and arguments[0][1].upper() != "CLEO.ASI":
            found.append((at, "note", "the Windows library %s is never found" % arguments[0][1]))
    return found, unknown


def report(path, commands, port, everything):
    print(path)
    if not re.search(r"\.(cs[345]?|cm|s)$", path, re.I):
        print("  Can't work: this isn't a .cs script. Windows' .asi, .dll and .cleo files are programs for a PC.")
        return True
    with open(path, "rb") as file:
        script = Script(file.read(), commands)
    found, unknown = check(script, port)
    for kind, title in ((STOP, "The script stops where it gets to one of these:"), ("note", "It goes on without these:"),
                        (STORY, "It writes these variables of the game's own scripts. That can change the story, and it stays in the save:")):
        places = {}
        for at, this, text in sorted(found):
            if this == kind:
                places.setdefault(text, []).append(at)
        if places:
            print("  " + title)
        for text, where in places.items():
            shown = where if everything else where[:3]
            print("    %s (at %s%s)" % (text, ", ".join(map(str, shown)), " and %d more" % (len(where) - len(shown)) if len(where) > len(shown) else ""))
    if unknown:
        print("  %d uses of the PC game's memory are at places worked out while it runs: they can't be checked here." % unknown)
    stops = {at for at, kind, _ in found if kind == STOP}
    if stops & script.always():
        print("  Can't work: it stops at its start, at %d." % min(stops & script.always()))
    elif stops:
        print("  May stop: only if it gets to one of the %d places above. Scripts often check for a PC plugin before they use it." % len(stops))
    else:
        print("  Should work: %d commands read, and this port has them all." % len(script.found))
    return any(kind != "note" for _, kind, _ in found)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("scripts", nargs="+", metavar="script.cs")
    parser.add_argument("--library", metavar="sa.json")
    parser.add_argument("--all", action="store_true")
    options = parser.parse_args()
    try:
        commands, port = library(options.library), Port()
        return int(any([report(path, commands, port, options.all) for path in options.scripts]))
    except (OSError, ValueError, KeyError) as problem:
        print("check-cs:", problem if not isinstance(problem, KeyError) else "tools/check-cs.py doesn't know the size of %s" % problem, file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
