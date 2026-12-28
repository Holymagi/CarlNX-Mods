#!/bin/sh
# tools/in.sh switch|arm64 <folder> <command...>: runs a command in a build container, in that folder of the workspace.
# CARLNX=<folder> takes the game's headers from another checkout than CarlNX/. It is never written to.
# The devkitPro image is always the same one, so that the same source gives the same files (check-carlnx.sh needs that)
root=$(cd "$(dirname "$0")/.." && pwd)
case $1 in switch) image=docker.io/devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282 ;; arm64) image=carlnx-arm64 ;; *) exit 2 ;; esac
folder=$2
shift 2
carlnx=$(realpath "${CARLNX:-$root/CarlNX}")
exec "${CONTAINER:-podman}" run --rm -e CARLNX="$carlnx" -v "$root:$root" -v "$carlnx:$carlnx:$([ "${CONTAINER:-podman}" = podman ] && echo O || echo ro)" -w "$root/$folder" "$image" "$@"
