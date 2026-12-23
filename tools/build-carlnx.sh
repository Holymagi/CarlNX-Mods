#!/bin/sh
# Builds the untouched CarlNX clone (an overlay: it is never written) into build/, with the symbols file the mods need.
# CARLNX=<folder> takes another checkout, OUT=<folder> another place than build/, VERSION=<number> what it calls itself
#   tools/build-carlnx.sh switch   build/switch/gta_sa.nro + gta_sa.symbols.txt
#   tools/build-carlnx.sh arm64    build/arm64/gta_sa, headless ARM64 Linux, for testing mods on a PC
set -e
root=$(cd "$(dirname "$0")/.." && pwd)
jobs=${JOBS:-8}
carlnx=$(realpath "${CARLNX:-$root/CarlNX}")
mkdir -p "${OUT:=$root/build}"
out=$(realpath "$OUT")
run() { podman run --rm -e PYTHONDONTWRITEBYTECODE=1 -e JOBS="$jobs" -e VERSION="$VERSION" -v "$carlnx:/src:O" -v "$out:/out" -v "$root/tools:/tools:ro" "$@"; }
case $1 in
switch)
    run -e PKG_CONFIG_LIBDIR=/opt/devkitpro/portlibs/switch/lib/pkgconfig docker.io/devkitpro/devkita64 sh -c '
        python3 /tools/fix-include-case.py /src && cmake -S /src/port/linux -B /out/switch -DCMAKE_TOOLCHAIN_FILE=/opt/devkitpro/cmake/devkitA64.cmake \
            -DGTASA_PORT_ARCH=aarch64 -DGTASA_PORT_AUDIO=openal -DGTASA_PORT_USERTRACKS=drmp3 -DCARLNX_BETA_BUILD=ON ${VERSION:+-DGTASA_NRO_VERSION=$VERSION} &&
        cmake --build /out/switch --target gta_sa_nro -j$JOBS' ;;
arm64)
    podman image exists carlnx-arm64 || podman build -t carlnx-arm64 -f "$root/tools/Containerfile.arm64" "$root/tools"
    run carlnx-arm64 sh -c '
        python3 /tools/fix-include-case.py /src && cmake -G Ninja -S /src/port/linux -B /out/arm64 -DCMAKE_TOOLCHAIN_FILE=/tools/arm64.cmake -DCMAKE_BUILD_TYPE=Release \
            "-DCMAKE_CXX_FLAGS=-include algorithm" \
            -DGTASA_PORT_ARCH=aarch64 -DGTASA_PORT_WINDOW=headless -DGTASA_PORT_RENDERER=null -DGTASA_PORT_AUDIO=null &&
        cmake --build /out/arm64 --target gta_sa -j$JOBS' ;;
*) sed -n '2,4p' "$0"; exit 1 ;;
esac
