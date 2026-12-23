#!/bin/sh
# tools/run-citron.sh <nro on the SD card, e.g. CarlNX-ASI/CarlNX-ASI.nro> <seconds> [picture.png]: runs it in Citron,
# or the full path of another program, takes a picture of Citron's window (only when it's the active one) and stops it
case $1 in /*) program=$1 ;; *) program=$HOME/.local/share/citron/sdmc/switch/$1 ;; esac
# without the desktop theme: Citron can crash loading its icons while it lists the games
env -u XDG_CURRENT_DESKTOP -u KDE_FULL_SESSION -u KDE_SESSION_VERSION XDG_DATA_DIRS=/nonexistent DESKTOPINTEGRATION=1 "${CITRON:-$HOME/Applications/citron.appimage}" -g "$program" >/dev/null 2>&1 &
pid=$!
sleep "$2"
[ "$3" ] && spectacle -b -n -a -o "$3" 2>/dev/null
kill -9 $(ps -o pid= --ppid $pid) $pid 2>/dev/null # it asks before it closes
wait $pid 2>/dev/null
echo "citron ended with $?"
