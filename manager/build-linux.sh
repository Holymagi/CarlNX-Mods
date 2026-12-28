#!/bin/sh
# manager/build-linux.sh: the Mod Manager for Linux, with the newest package of build/ in it:
# build/CarlNX_Mod_Manager_<version>_linux-x86_64.AppImage and .tar.gz. Needs podman, or docker with CONTAINER=docker.
# It builds in Ubuntu 22.04, because the program needs a C library at least as new as the one it was built with.
set -e
cd "$(dirname "$0")/.."
image=docker.io/library/ubuntu@sha256:45e9ddc6895604674618a409ca9f73d301da8fdb75fe330e8e9a27b3b219e4ad
if [ "$1" != inside ]; then
    exec "${CONTAINER:-podman}" run --rm -v "$PWD:$PWD" -w "$PWD" "$image" sh manager/build-linux.sh inside
fi

export DEBIAN_FRONTEND=noninteractive PIP_ROOT_USER_ACTION=ignore
apt-get -qq update
apt-get -qq install -y --no-install-recommends python3-pip python3-tk libpython3.10 binutils squashfs-tools xvfb fontconfig fonts-dejavu-core ca-certificates curl >/dev/null
python3 -m pip install -q -r manager/requirements.txt pyinstaller==6.11.1

version=$(PYTHONPATH=manager python3 -c 'import mods, re; print(re.search(r"_v([\d.]+)\.zip", mods.find_package() or "")[1])')
name=CarlNX_Mod_Manager
out=build/linux
file=build/${name}_${version}_linux-x86_64
rm -rf "${out:?}"
python3 manager/test_mods.py
python3 manager/build.py "$out/all"
# Without the font libraries: the desktop's own read its font settings, which are newer than these
set --
for one in fontconfig freetype png16 expat brotlicommon brotlidec uuid z; do set -- "$@" --exclude="lib$one.so.*"; done
tar -C "$out/all" --owner=0 --group=0 "$@" -czf "$file.tar.gz" "$name"
tar -C "$out" -xzf "$file.tar.gz"
xvfb-run -a "$out/$name/$name" --self-test

# An AppImage is its runtime with the program's folder behind it, as a squashfs image
app=$out/AppDir
mkdir -p "$app"
cp -r "$out/$name" "$app/program"
cp manager/icon.png "$app/carlnx-mod-manager.png"
ln -s carlnx-mod-manager.png "$app/.DirIcon"
cat > "$app/carlnx-mod-manager.desktop" <<END
[Desktop Entry]
Type=Application
Name=CarlNX Mod Manager
Comment=Puts PC mods in the right folders for CarlNX
Comment[id]=Menaruh mod PC di folder yang benar untuk CarlNX
Exec=$name %f
Icon=carlnx-mod-manager
Categories=Game;Utility;
MimeType=application/zip;application/x-7z-compressed;application/vnd.rar;
Terminal=false
END
cat > "$app/AppRun" <<END
#!/bin/sh
exec "\$(dirname "\$(readlink -f "\$0")")/program/$name" "\$@"
END
chmod +x "$app/AppRun"
curl -fsSL -o "$out/runtime" https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
echo "2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d  $out/runtime" | sha256sum -c --quiet
mksquashfs "$app" "$out/image" -root-owned -noappend -comp zstd -quiet -no-progress
cat "$out/runtime" "$out/image" > "$file.AppImage"
chmod +x "$file.AppImage"
xvfb-run -a "$file.AppImage" --appimage-extract-and-run --self-test
ls -l "$file".*
