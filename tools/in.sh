#!/bin/sh
# tools/in.sh switch|arm64 <folder> <command...>: runs a command in a build container, in that folder of the workspace.
# CARLNX=<folder in the workspace> takes the game's headers from another checkout than CarlNX/
root=$(cd "$(dirname "$0")/.." && pwd)
case $1 in switch) image=docker.io/devkitpro/devkita64 ;; arm64) image=carlnx-arm64 ;; *) exit 2 ;; esac
folder=$2
shift 2
exec podman run --rm ${CARLNX:+-e CARLNX="$(realpath "$CARLNX")"} -v "$root:$root" -v "$root/CarlNX:$root/CarlNX:O" -w "$root/$folder" "$image" "$@"
