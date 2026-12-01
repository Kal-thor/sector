#!/usr/bin/env bash
# Sector on the STOCK KDE desktop (no custom desktop). Reversible.
#   sector.sh install    install the helper to ~/.local, start it now and at every login,
#                        and make Dolphin show hidden files in ~/Desktop only
#   sector.sh update     reinstall the current build and restart the helper
#   sector.sh uninstall  show every fenced icon again, stop the helper, remove it and
#                        put the Dolphin settings back (fences config is kept)
#   sector.sh status
# Fenced desktop icons are hidden through ~/Desktop/.hidden; the helper only
# ever touches the lines it added. Works from a text console (Ctrl+Alt+F3).
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
uid=$(id -u)
export DBUS_SESSION_BUS_ADDRESS=${DBUS_SESSION_BUS_ADDRESS:-unix:path=/run/user/$uid/bus}
export XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/user/$uid}
state=$HOME/.local/share/sector-install
unit=$HOME/.config/systemd/user/sector.service
helper=$HOME/.local/libexec/sector
desktop=$(xdg-user-dir DESKTOP 2>/dev/null || echo "$HOME/Desktop")
xattr=user.kde.fm.viewproperties#1
appletsrc=plasma-org.kde.plasma.desktop-appletsrc
mousekey='RightButton;ControlModifier'
plugin=io.github.kal_thor.sector.draw
# Ctrl+middle-click: quick-hide (middle-click alone keeps KDE's paste).
quickkey='MiddleButton;ControlModifier'
quickplugin=io.github.kal_thor.sector.quickhide
envfile=$HOME/.config/plasma-workspace/env/sector.sh
plugins=$HOME/.local/lib/qt6/plugins
# Earlier builds were called "plasma-fences"; migrate_old moves their install over.
old_unit=$HOME/.config/systemd/user/plasma-fences.service
old_state=$HOME/.local/share/plasma-fences-install
old_config=$HOME/.config/plasma-fences
old_plugin=local.plasma.fences.draw
old_envfile=$HOME/.config/plasma-workspace/env/plasma-fences.sh
say(){ printf '[sector] %s\n' "$*"; }
die(){ say "ERROR: $*"; exit 1; }

install_files(){
  [ -x "$root/build/src/app/sector" ] || die "build missing; run tools/test.sh first"
  mkdir -p "$state"
  cmake --install "$root/build" --prefix "$HOME/.local" > "$state/cmake-install.log"
  cp "$root/build/install_manifest.txt" "$state/installed-files"
  # Only the login unit may start the helper; no D-Bus auto-start.
  rm -f "$HOME/.local/share/dbus-1/services/io.github.kal_thor.sector.service"
}
write_unit(){
  mkdir -p "$(dirname "$unit")"
  cat > "$unit" <<EOF
[Unit]
Description=Sector desktop fences
PartOf=graphical-session.target
After=plasma-plasmashell.service

[Service]
ExecStart=$helper
Restart=on-failure
RestartSec=2
Slice=session.slice

[Install]
WantedBy=plasma-workspace.target
EOF
  systemctl --user daemon-reload
}
dolphin_on(){
  # Per-folder view memory (Configure Dolphin > View > "Remember display style
  # for each folder") plus "show hidden files" for ~/Desktop only.
  if [ ! -e "$state/dolphin-before" ]; then
    { printf 'GlobalViewProps=%s\n' "$(kreadconfig6 --file dolphinrc --group General --key GlobalViewProps)"
      getfattr --only-values -n "$xattr" "$desktop" 2>/dev/null > "$state/desktop-viewprops-before" && echo "DesktopProps=1" || echo "DesktopProps=0"
    } > "$state/dolphin-before"
  fi
  kwriteconfig6 --file dolphinrc --group General --key GlobalViewProps false
  local stamp; stamp=$(date +%Y,%-m,%-d,%-H,%-M,%-S.000)
  printf '[Dolphin]\nTimestamp=%s\nVersion=4\n\n[Settings]\nHiddenFilesShown=true\n' "$stamp" > "$state/desktop-viewprops"
  setfattr -n "$xattr" -v "$(cat "$state/desktop-viewprops")" "$desktop"
  say "Dolphin: per-folder view memory on; ~/Desktop shows hidden (fenced) files"
}
dolphin_off(){
  [ -e "$state/dolphin-before" ] || return 0
  local global props
  global=$(sed -n 's/^GlobalViewProps=//p' "$state/dolphin-before")
  props=$(sed -n 's/^DesktopProps=//p' "$state/dolphin-before")
  if [ -n "$global" ]; then kwriteconfig6 --file dolphinrc --group General --key GlobalViewProps "$global"
  else kwriteconfig6 --file dolphinrc --group General --key GlobalViewProps --delete; fi
  # Only undo the Desktop setting if it is still the one we wrote.
  if [ "$(getfattr --only-values -n "$xattr" "$desktop" 2>/dev/null)" = "$(cat "$state/desktop-viewprops" 2>/dev/null)" ]; then
    if [ "$props" = 1 ]; then setfattr -n "$xattr" -v "$(cat "$state/desktop-viewprops-before")" "$desktop"
    else setfattr -x "$xattr" "$desktop"; fi
  fi
  rm -f "$state/dolphin-before" "$state/desktop-viewprops" "$state/desktop-viewprops-before"
  say "Dolphin settings restored"
}
stop_others(){
  # A trial helper (sector-helper) or a stray copy must not hold the config lock.
  systemctl --user stop sector-helper 2>/dev/null || true
  if busctl --user status io.github.kal_thor.sector >/dev/null 2>&1 && ! systemctl --user is-active --quiet sector; then
    qdbus6 io.github.kal_thor.sector /Fences io.github.kal_thor.sector.Quit >/dev/null 2>&1 || true
    for _ in $(seq 20); do busctl --user status io.github.kal_thor.sector >/dev/null 2>&1 || break; sleep 0.25; done
  fi
}

mouse_get(){ kreadconfig6 --file "$appletsrc" --group ActionPlugins --group 0 --key "$1"; }
mouse_set(){ kwriteconfig6 --file "$appletsrc" --group ActionPlugins --group 0 --key "$1" "$2"; }
restart_shell(){
  systemctl --user reset-failed plasma-plasmashell 2>/dev/null || true
  systemctl --user restart plasma-plasmashell
  for _ in $(seq 40); do systemctl --user is-active --quiet plasma-plasmashell && return 0; sleep 0.5; done
  die "plasmashell did not come back; run: systemctl --user start plasma-plasmashell"
}
draw_on(){
  # Plasma loads mouse-action plugins from QT_PLUGIN_PATH; make ~/.local's visible
  # at every login and to the running session's services.
  mkdir -p "$(dirname "$envfile")"
  printf 'case ":$QT_PLUGIN_PATH:" in *":%s:"*) ;; *) export QT_PLUGIN_PATH="%s${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}";; esac\n' "$plugins" "$plugins" > "$envfile"
  local current; current=$(systemctl --user show-environment | sed -n 's/^QT_PLUGIN_PATH=//p')
  case ":$current:" in *":$plugins:"*) ;; *) systemctl --user set-environment "QT_PLUGIN_PATH=$plugins${current:+:$current}";; esac
  # Each mouse action is bound only if its button is free; one shell restart for all.
  local want=() key plug mark label bound
  for spec in "$mousekey|$plugin|mouse-bound|Ctrl+right-click draws a fence" "$quickkey|$quickplugin|mouse-bound-quickhide|Ctrl+middle-click hides and shows sectors"; do
    IFS='|' read -r key plug mark label <<<"$spec"
    [ -e "$state/$mark" ] && continue
    bound=$(mouse_get "$key")
    if [ "$bound" = "$plug" ]; then echo bound > "$state/$mark"; continue; fi
    if [ -n "$bound" ]; then say "${key%%;*}+Ctrl is already used by $bound; left alone (the keyboard shortcut still works)"; continue; fi
    want+=("$spec")
  done
  [ ${#want[@]} -gt 0 ] || return 0
  systemctl --user stop plasma-plasmashell
  # A missing group means Plasma's defaults; keep them when adding ours.
  [ -n "$(mouse_get 'RightButton;NoModifier')" ] || { mouse_set 'RightButton;NoModifier' org.kde.contextmenu; mouse_set 'MiddleButton;NoModifier' org.kde.paste; }
  for spec in "${want[@]}"; do
    IFS='|' read -r key plug mark label <<<"$spec"
    mouse_set "$key" "$plug"; echo bound > "$state/$mark"
  done
  restart_shell
  for spec in "${want[@]}"; do IFS='|' read -r key plug mark label <<<"$spec"; say "$label (change it in Desktop and Wallpaper > Mouse Actions)"; done
}
draw_off(){
  rm -f "$envfile"
  local changed=0 key plug mark
  for spec in "$mousekey|$plugin|mouse-bound" "$quickkey|$quickplugin|mouse-bound-quickhide"; do
    IFS='|' read -r key plug mark <<<"$spec"
    [ -e "$state/$mark" ] || continue
    rm -f "$state/$mark"
    if [ "$(mouse_get "$key")" = "$plug" ]; then
      [ $changed = 1 ] || systemctl --user stop plasma-plasmashell
      kwriteconfig6 --file "$appletsrc" --group ActionPlugins --group 0 --key "$key" --delete; changed=1
    fi
  done
  [ $changed = 0 ] || { restart_shell; say "desktop mouse actions removed"; }
}

migrate_old(){
  # Keeps every fence, setting and hidden icon: stopping the helper does not
  # show fenced icons again, and the hidden-icon record moves with the config.
  [ -e "$old_unit" ] || [ -d "$old_state" ] || [ -d "$old_config" ] || return 0
  say "moving the earlier plasma-fences install over to Sector"
  systemctl --user disable --now plasma-fences.service >/dev/null 2>&1 || true
  rm -f "$old_unit"; systemctl --user daemon-reload
  [ -f "$old_state/installed-files" ] && xargs -d '\n' rm -f < "$old_state/installed-files"
  rm -f "$old_state/installed-files"
  rm -rf "$HOME/.local/share/plasma-fences"
  if [ -d "$old_config" ] && [ ! -e "$HOME/.config/sector" ]; then mv "$old_config" "$HOME/.config/sector"; fi
  if [ -d "$old_state" ]; then mkdir -p "$state"; cp -a "$old_state/." "$state/"; rm -rf "$old_state"; fi
  rm -f "$old_envfile"
  # Free Meta+Shift+N so Sector's own shortcut can take it.
  qdbus6 org.kde.kglobalaccel /kglobalaccel org.kde.KGlobalAccel.unregister plasma-fences draw-fence >/dev/null 2>&1 || true
  if [ "$(mouse_get "$mousekey")" = "$old_plugin" ]; then
    systemctl --user stop plasma-plasmashell
    mouse_set "$mousekey" "$plugin"; echo bound > "$state/mouse-bound"
    restart_shell
  fi
}

case "${1:-status}" in
install)
  grep -q '^plugin=local.sector.desktop' "$HOME/.config/plasma-org.kde.plasma.desktop-appletsrc" \
    && die "the desktop still uses the Sector trial; run tools/real-trial.sh stock and uninstall first"
  migrate_old; install_files; write_unit; stop_others
  systemctl --user enable --now sector.service >/dev/null 2>&1
  dolphin_on
  draw_on
  sleep 2
  systemctl --user is-active --quiet sector || die "helper did not start: journalctl --user -u sector"
  say "installed; helper running and enabled at login; Meta+Shift+N draws a new fence, Meta+Shift+D hides/shows sectors"
  ;;
update)
  if [ -e "$old_unit" ] || [ -d "$old_config" ]; then die "an earlier plasma-fences install is present; run: $0 install"; fi
  install_files; systemctl --user restart sector.service
  { [ -e "$state/mouse-bound" ] && [ -e "$state/mouse-bound-quickhide" ]; } || draw_on
  say "updated and restarted"
  ;;
uninstall)
  # Show every fenced icon again first (running helper or offline), then remove.
  if [ -x "$helper" ]; then "$helper" --release-desktop || say "warning: release reported an error"; fi
  systemctl --user disable --now sector.service >/dev/null 2>&1 || true
  rm -f "$unit"; systemctl --user daemon-reload
  draw_off
  [ -f "$state/installed-files" ] && xargs -d '\n' rm -f < "$state/installed-files"
  rm -f "$state/installed-files"
  dolphin_off
  say "uninstalled; fences kept in ~/.config/sector, every icon is back on the desktop"
  ;;
status)
  say "helper: $(systemctl --user is-active sector 2>/dev/null || true), at login: $(systemctl --user is-enabled sector 2>/dev/null || true)"
  say "hidden by fences: $(python3 -c 'import json,sys; print(", ".join(json.load(open(sys.argv[1]))["owned"]) or "none")' "$HOME/.config/sector/desktop-hidden.json" 2>/dev/null || echo none)"
  ;;
*) die "usage: $0 install|update|uninstall|status";;
esac
