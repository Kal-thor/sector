#!/usr/bin/env bash
# Sector real-desktop trial (reversible).
#   real-trial.sh start      snapshot, install to ~/.local, switch the desktop to Sector, start the helper
#   real-trial.sh stock      go back to stock Folder View (keeps fences and installed files)
#   real-trial.sh uninstall  remove the installed trial files (only while on stock)
#   real-trial.sh update     reinstall the current build (helper, package, module) and restart them
#   real-trial.sh status
# Works from a text console too (Ctrl+Alt+F3, log in, run `real-trial.sh stock`).
# Nothing is enabled at login: after a reboot the helper is not running, and the
# desktop shows every icon loose (fail-open) until `start-helper` or `stock`.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
uid=$(id -u)
export DBUS_SESSION_BUS_ADDRESS=${DBUS_SESSION_BUS_ADDRESS:-unix:path=/run/user/$uid/bus}
export XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/user/$uid}
cfg=$HOME/.config/plasma-org.kde.plasma.desktop-appletsrc
state=$HOME/.local/share/sector-trial
migrate=$root/native-desktop/packaging/migrate_config.py
stage=$root/native-desktop/stage/share/plasma/plasmoids/local.sector.desktop
module=$root/native-desktop/build/qml/local/sector
helper=$HOME/.local/libexec/sector
version=$(plasmashell --version | awk '{print $2}')
say(){ printf '[sector-trial] %s\n' "$*"; }
die(){ say "ERROR: $*"; exit 1; }

shell_owner(){ busctl --user status org.kde.plasmashell >/dev/null 2>&1; }
# The helper must only run under the sector-helper unit. A D-Bus activation file
# would let KWin's panel watcher resurrect it after `stock` or a stop.
no_activation(){ rm -f "$HOME/.local/share/dbus-1/services/io.github.kal_thor.sector.service"; }
quit_helper(){
  systemctl --user stop sector-helper 2>/dev/null || true
  if busctl --user status io.github.kal_thor.sector >/dev/null 2>&1; then
    qdbus6 io.github.kal_thor.sector /Fences io.github.kal_thor.sector.Quit >/dev/null 2>&1 || true
    for _ in $(seq 20); do busctl --user status io.github.kal_thor.sector >/dev/null 2>&1 || break; sleep 0.25; done
  fi
}
eval_js(){ qdbus6 org.kde.plasmashell /PlasmaShell org.kde.PlasmaShell.evaluateScript "$1"; }
desktop_types(){ eval_js 'var o="";desktops().forEach(function(d){o+=d.id+" "+d.type+"\n"});print(o)'; }

stop_shell(){
  systemctl --user stop plasma-plasmashell || true
  for _ in $(seq 40); do shell_owner || return 0; sleep 0.5; done
  die "plasmashell did not stop"
}
start_shell(){
  systemctl --user reset-failed plasma-plasmashell 2>/dev/null || true
  systemctl --user start plasma-plasmashell
  for _ in $(seq 60); do
    if shell_owner && out=$(desktop_types 2>/dev/null) && [ -n "$out" ]; then return 0; fi
    sleep 0.5
  done
  return 1
}
switch(){ # $1 source plugin, $2 target plugin, $3 label, $4 config format version (default: running Plasma)
  local ts=$(date +%Y%m%d-%H%M%S) ids=() args=()
  read -r -a ids < "$state/containments"
  for id in "${ids[@]}"; do args+=(--containment-id "$id"); done
  local common=(--config "$cfg" --backup "$HOME/.config/sector-trial-$ts-$3.backup"
    --manifest "$HOME/.config/sector-trial-$ts-$3.json" "${args[@]}"
    --source-plugin "$1" --target-plugin "$2" --plasma-version "${4:-$version}")
  stop_shell
  local dry sha
  dry=$(python3 "$migrate" migrate "${common[@]}")
  sha=$(python3 -c 'import json,sys; print(json.loads(sys.stdin.read())["original_sha256"])' <<<"$dry")
  python3 "$migrate" migrate "${common[@]}" --write --offline --expected-sha256 "$sha" > "$state/migrate-$ts-$3.json"
  say "config switched $1 -> $2 (recovery files ~/.config/sector-trial-$ts-$3.*)"
}

case "${1:-status}" in
start)
  [ -e "$state/active" ] && die "trial already active; use status or stock"
  case "$version" in 6.8.2|6.8.3) ;; *) die "Plasma $version not tested (6.8.2/6.8.3 only)";; esac
  [ -d "$stage" ] && [ -d "$module" ] && [ -x "$root/build/src/app/sector" ] || die "build/stage missing; run tests first"
  mkdir -p "$state"
  ids=$(desktop_types | awk '$2=="org.kde.plasma.folder"{printf "%s ", $1}')
  [ -n "$ids" ] || die "no Folder View desktop found"
  echo "$ids" > "$state/containments"
  echo "$version" > "$state/plasma-version"
  snap=$state/snapshot-$(date +%Y%m%d-%H%M%S); mkdir -p "$snap"
  cp -a "$cfg" "$HOME/.config/plasmashellrc" "$snap/"
  (cd "$HOME/Desktop" && find . -printf '%p\t%i\t%s\t%T@\t%l\n' | sort) > "$snap/desktop-files.tsv"
  echo "$snap" > "$state/snapshot"
  say "snapshot in $snap; desktop containment(s): $ids"
  # install (user-local only; list everything for uninstall)
  [ -e "$HOME/.local/lib/qml/local/sector" ] && die "~/.local/lib/qml/local/sector already exists"
  cmake --install "$root/build" --prefix "$HOME/.local" > "$state/cmake-install.log"
  cp "$root/build/install_manifest.txt" "$state/installed-files"
  no_activation
  mkdir -p "$HOME/.local/lib/qml/local"; cp -r "$module" "$HOME/.local/lib/qml/local/sector"
  echo "$HOME/.local/lib/qml/local/sector" > "$state/installed-dirs"
  kpackagetool6 -t Plasma/Applet -i "$stage" >/dev/null
  say "installed helper, Sector package and module to ~/.local"
  switch org.kde.plasma.folder local.sector.desktop forward
  touch "$state/active"
  if start_shell && desktop_types | grep -q 'local.sector.desktop'; then
    say "Plasma is running the Sector desktop"
  else
    say "Sector desktop did not load; returning to stock automatically"
    "$0" stock; exit 1
  fi
  "$0" start-helper
  ;;
start-helper)
  systemctl --user is-active --quiet sector-helper && { say "helper already running"; exit 0; }
  no_activation; quit_helper
  systemctl --user reset-failed sector-helper 2>/dev/null || true
  systemd-run --user --unit=sector-helper --collect -p Restart=no "$helper" >/dev/null
  say "helper started (unit sector-helper; not started at login)"
  ;;
update)
  [ -e "$state/active" ] || die "trial not active"
  cmake --install "$root/build" --prefix "$HOME/.local" > "$state/cmake-install.log"
  sort -u "$state/installed-files" "$root/build/install_manifest.txt" -o "$state/installed-files"
  no_activation
  rm -rf "$HOME/.local/lib/qml/local/sector"; cp -r "$module" "$HOME/.local/lib/qml/local/sector"
  kpackagetool6 -t Plasma/Applet -u "$stage" >/dev/null
  quit_helper
  stop_shell
  start_shell && desktop_types | grep -q 'local.sector.desktop' || { say "Sector desktop did not load after update; returning to stock"; "$0" stock; exit 1; }
  "$0" start-helper
  say "updated and restarted"
  ;;
stock)
  [ -e "$state/containments" ] || die "no trial state found"
  no_activation; quit_helper
  if grep -q '^plugin=local.sector.desktop' "$cfg"; then
    # Returning to stock must keep working after a KDE update. The migration tool
    # only accepts tested versions, so use the version the trial was started on:
    # the change is the same single plugin= line either way.
    started=$(cat "$state/plasma-version" 2>/dev/null || echo 6.8.3)
    [ "$started" = "$version" ] || say "Plasma is now $version (trial started on $started); returning to stock anyway"
    switch local.sector.desktop org.kde.plasma.folder back "$started"
  else
    say "config already on stock Folder View"; stop_shell
  fi
  start_shell || die "plasmashell did not come back; run: systemctl --user start plasma-plasmashell"
  desktop_types | grep -q 'org.kde.plasma.folder' || die "stock desktop not loaded"
  rm -f "$state/active"
  say "back on stock Folder View; fences config kept in ~/.config/sector"
  ;;
uninstall)
  [ -e "$state/active" ] && die "still on the trial; run stock first"
  grep -q '^plugin=local.sector.desktop' "$cfg" && die "config still references Sector"
  kpackagetool6 -t Plasma/Applet -r local.sector.desktop >/dev/null 2>&1 || true
  [ -f "$state/installed-files" ] && xargs -d '\n' rm -f < "$state/installed-files"
  [ -f "$state/installed-dirs" ] && xargs -d '\n' rm -rf < "$state/installed-dirs"
  rm -f "$state/installed-files" "$state/installed-dirs"
  say "trial files removed (snapshot and fence config kept)"
  ;;
status)
  say "trial: $([ -e "$state/active" ] && echo active || echo inactive)"
  say "desktop: $(desktop_types 2>/dev/null | tr '\n' ' ')"
  say "helper: $(systemctl --user is-active sector-helper 2>/dev/null || true)"
  ;;
*) die "usage: $0 start|update|stock|start-helper|uninstall|status";;
esac
