#!/bin/sh
# tools/check-carlnx.sh <CarlNX repository> <tag> <CarlNX-Mods_v*.zip>: can the released plugins run on that CarlNX release?
# Builds them again with that version's headers. The same files byte for byte mean that nothing they use of the game's
# classes has changed. Then it looks for every name they need in that release's symbols file.
# Run it from the source the package was made of (its tag). The repository is only read.
set -e
root=$(cd "$(dirname "$0")/.." && pwd)
[ $# = 3 ] || { sed -n '2,6p' "$0"; exit 2; }
repository=$1 tag=$2 package=$(realpath "$3")
work=$root/build/check/$tag
url=https://github.com/Holymagi/CarlNX/releases/download/$tag
rm -rf "$work"
mkdir -p "$work/CarlNX" "$work/package"
git -C "$repository" archive "$tag" src port | tar -x -C "$work/CarlNX"
python3 -m zipfile -e "$package" "$work/package"
version=$(python3 -c 'import glob, json, sys; print(json.load(open(glob.glob(sys.argv[1] + "/*/carlnx_mods.json")[0]))["version"])' "$work/package")
curl -fsSL -o "$work/gta_sa.nro" "$url/gta_sa.nro"
curl -fsSL -o "$work/gta_sa.elf.symbols.txt" "$url/gta_sa.elf.symbols.txt" || { echo "NO: $tag has no gta_sa.elf.symbols.txt in its release, so no mod can load"; exit 1; }

good=1
for one in modloader:modloader cleo:CLEO5; do
    plugin=${one%%:*}.asi folder=Carlnx-${one#*:}/carlnx
    CARLNX=$work/CarlNX "$root/tools/in.sh" switch "$folder" make -s -j8 TARGET=switch OUT="$work/$folder" "$work/$folder/$plugin"
    released=$(echo "$work"/package/*/switch/CarlNX/"$plugin")
    if cmp -s "$work/$folder/$plugin" "$released"; then echo "$plugin: the same with $tag's headers"; else echo "$plugin: DIFFERENT with $tag's headers"; good=; fi
    python3 "$root/Carlnx-Ultimate-ASI-Loader/carlnx/sdk/check-asi.py" "$released" "$work/gta_sa.elf.symbols.txt" --ours || good=
done
rm -rf "$work/CarlNX"
if [ ! "$good" ]; then
    echo "NO: look at what changed in the game's headers. The plugins may need a new release for $tag"
    exit 1
fi
sum() { sha256sum "$work/$1" | cut -d' ' -f1; }
echo "YES: CarlNX-Mods $version can run on $tag. For checked.json:"
printf '    {"version": "%s", "mods": "%s", "gta_sa.nro": "%s", "gta_sa.elf.symbols.txt": "%s"}\n' "$tag" "$version" "$(sum gta_sa.nro)" "$(sum gta_sa.elf.symbols.txt)"
