#!/usr/bin/env python3
"""tools/story-vars.py <main.scm> [sa.json]: makes tools/story_vars.json for tools/check-cs.py: the numbers of the global variables that
one of the game's scripts writes and another one reads. A mod that writes them too can change the story's progress.

main.scm is the PC game's 1.0 one, from your own copy: only the numbers are kept."""
import bisect, collections, importlib.util, json, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("check_cs", os.path.join(HERE, "check-cs.py"))
check = importlib.util.module_from_spec(spec)
spec.loader.exec_module(check)


def story_variables(data, commands):
    # the file's parts, each with a jump to the next: variables, models, missions, and then the scripts
    at = [0]
    for _ in range(4):
        at.append(struct.unpack_from("<i", data, at[-1] + 3)[0])
    count, = struct.unpack_from("<H", data, at[2] + 16)
    missions = struct.unpack_from("<%dI" % count, data, at[2] + 24)
    reader = check.Script(b"", commands)
    reader.data = data
    reads, writes, place, script = collections.defaultdict(set), collections.defaultdict(set), at[4], "main"
    while place < len(data):
        try:
            number, arguments, end = reader.read(place)
        except (ValueError, IndexError, struct.error):  # data between the commands
            place += 1
            continue
        if place >= missions[0]:
            script = bisect.bisect_right(missions, place)
        elif number == 0x03A4:  # script_name
            script = arguments[0][1]
        written = commands[number][5]
        changes = not commands[number][1].startswith("set_")
        for i, argument in enumerate(arguments):
            for variable in check.variables(argument):
                if i in written:
                    writes[variable].add(script)
                if i not in written or (changes and i == 0):
                    reads[variable].add(script)
        place = end
    return sorted(one for one in reads if any(a != b for a in writes[one] for b in reads[one] - writes[one]))


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as file:
        found = story_variables(file.read(), check.library(sys.argv[2] if len(sys.argv) > 2 else None))
    with open(os.path.join(HERE, "story_vars.json"), "w") as file:
        json.dump(found, file, separators=(",", ":"))
        file.write("\n")
    print(len(found), "variables")
