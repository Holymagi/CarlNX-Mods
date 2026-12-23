#!/bin/sh
# tests/setup.sh <game folder>: puts the test scripts there. Then run the game and compare
# <game folder>/cleo/result.txt with tests/expected.txt
here=$(dirname "$0"); to=$1/cleo
mkdir -p "$to/cleo_text"
rm -f "$to/result.txt" "$to/saved.txt" "$to/mission.txt"
python3 "$here/asm.py" "$here/test.txt" "$to/test.cs"
python3 "$here/asm.py" "$here/child.txt" "$to/test_child.s"
python3 "$here/asm.py" "$here/module.txt" "$to/test_module.s"
python3 "$here/asm.py" "$here/bad.txt" "$to/bad.cs"
python3 "$here/asm.py" "$here/saved.txt" "$to/saved.cs"
python3 "$here/asm.py" "$here/starter.txt" "$to/starter.cs"
python3 "$here/asm.py" "$here/mission.txt" "$to/test_mission.cm"
python3 "$here/asm.py" "$here/once.txt" "$to/once.cs"
printf '# a comment\r\nFXTTEST From a file  \r\n' > "$to/cleo_text/test.fxt"
