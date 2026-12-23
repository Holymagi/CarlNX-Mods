#!/bin/sh
# tools/run-headless.sh [frames] [NAME=value...]: starts a new game in build/testdata, with the .asi files there, on
# CarlNX's headless ARM64 Linux build. No mods with VANILLA=1.
# setarch -R: at some random addresses the C library is too far from the game for its functions to be hooked
root=$(cd "$(dirname "$0")/.." && pwd)
frames=${1:-600}
[ $# -gt 0 ] && shift
host=$root/Carlnx-Ultimate-ASI-Loader/carlnx/build/linux/asi_host.so
mount="-v $host:$host:ro"
[ "$VANILLA" ] && host= mount=
exec podman run --rm --network none --security-opt seccomp=unconfined -v "$root/build:$root/build" $mount -w "$root/build/testdata" carlnx-arm64 \
    env GTASA_USER_DIR="$root/build/testdata/user" CARLNX_ROOT="$root/build/testdata" GTASA_HEADLESS_FRAMES="$frames" \
    GTASA_PORT_PLAY=1 "$@" setarch -R qemu-aarch64 -L /usr/aarch64-linux-gnu -E LD_PRELOAD="$host" \
    "$root/build/arm64/gta_sa" --data "$root/build/testdata"
