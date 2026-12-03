#!/bin/bash
# menuprobe.sh X Y MX MY: right-click the desktop at X,Y, click the menu item at MX,MY
# (Enter Edit Mode), and log KWin activations, showingDesktop changes and final editMode.
V=~/Projects/tessera/tools/vinput.py
P=$(dirname "$0")/kwin-editprobe.js
X=${1:-1000}; Y=${2:-500}; MX=${3:-1080}; MY=${4:-638}
q=qdbus6
$q org.kde.KWin /Scripting org.kde.kwin.Scripting.unloadScript editprobe >/dev/null
id=$($q org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript "$P" editprobe)
$q org.kde.KWin /Scripting/Script$id org.kde.kwin.Script.run >/dev/null
out=${TMPDIR:-/tmp}/menuprobe-dbus.txt
timeout 7 dbus-monitor "interface='org.kde.KWin',member='showingDesktopChanged'" >"$out" 2>&1 &
sleep 0.5
echo "T0=$(date +%s%3N)"
python3 "$V" "move $X $Y" "click right" "sleep 0.8" "move $MX $MY" "sleep 0.3" "click left" "sleep 2.5"
echo "final edit=$($q org.kde.plasmashell /PlasmaShell org.freedesktop.DBus.Properties.Get org.kde.PlasmaShell editMode)"
$q org.kde.KWin /Scripting org.kde.kwin.Scripting.unloadScript editprobe >/dev/null
wait
journalctl --since "-10s" --no-pager -o cat | grep EDITPROBE | sed 's/|special.*//'
grep -A1 "member=showingDesktopChanged" "$out" | grep boolean | sed 's/^ */showingDesktop -> /'
