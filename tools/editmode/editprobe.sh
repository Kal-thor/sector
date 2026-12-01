#!/bin/bash
# editprobe.sh "<vinput steps>"... : enter edit mode, run vinput steps in background,
# print editMode + showingDesktop every 0.2 s with timestamps.
V=~/Projects/tessera/tools/vinput.py
qdbus6 org.kde.plasmashell /PlasmaShell org.freedesktop.DBus.Properties.Set org.kde.PlasmaShell editMode true
sleep 2
t0=$(date +%s%3N)
timeout 30 python3 "$V" "$@" >/dev/null 2>&1 &
vp=$!
last=""
while kill -0 $vp 2>/dev/null; do
  e=$(qdbus6 org.kde.plasmashell /PlasmaShell org.freedesktop.DBus.Properties.Get org.kde.PlasmaShell editMode)
  s=$(qdbus6 org.kde.KWin /KWin org.freedesktop.DBus.Properties.Get org.kde.KWin showingDesktop)
  cur="edit=$e showdesk=$s"
  [ "$cur" != "$last" ] && echo "$(( $(date +%s%3N) - t0 ))ms $cur"
  last=$cur
  sleep 0.2
done
echo "final $(qdbus6 org.kde.plasmashell /PlasmaShell org.freedesktop.DBus.Properties.Get org.kde.PlasmaShell editMode)"
