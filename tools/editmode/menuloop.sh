#!/bin/bash
# menuloop.sh N: run menuprobe.sh N times (leaving edit mode between runs), count successes.
N=${1:-5}; ok=0
for i in $(seq 1 "$N"); do
  qdbus6 org.kde.plasmashell /PlasmaShell org.freedesktop.DBus.Properties.Set org.kde.PlasmaShell editMode false
  sleep 1.2
  r=$(bash "$(dirname "$0")/menuprobe.sh" 2>&1 | grep '^final')
  echo "run $i: $r"
  [ "$r" = "final edit=true" ] && ok=$((ok+1))
done
qdbus6 org.kde.plasmashell /PlasmaShell org.freedesktop.DBus.Properties.Set org.kde.PlasmaShell editMode false
echo "entered edit mode $ok/$N"
