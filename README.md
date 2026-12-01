# Sector

Desktop fences for KDE Plasma 6, in the spirit of Stardock Fences. Sector runs on the
**stock** KDE desktop; nothing in Plasma is replaced or patched.

> Early development. It is used daily on one machine (Plasma 6.8, Wayland, one screen),
> but multi-monitor setups, Activities and auto-hiding panels are not tested yet.

## What it does
- **Fences:** translucent, movable, resizable boxes on the desktop that hold icons.
  Rename, lock, roll up, close, per-fence colour and transparency, or follow the theme.
- **Ownership like Fences:** dropping a desktop icon into a fence hides it from the loose
  desktop. Files never move. Removing the icon from the fence (or closing the fence)
  shows it on the desktop again.
- **Folder fences:** a fence can show a real folder, like the Folder View widget: browse
  into subfolders, KDE's file menu, Move / Copy / Link on drops.
- **Edge auto-hide:** dock a fence to any screen edge; it slides away to a thin bar or a
  name tab and comes back on hover. Separate transparency for the hidden bar and its name.
- **Draw a fence:** Meta+Shift+N or Ctrl+right-click on the desktop, then drag a box.
- **Snapping:** fences snap to each other and never overlap (can be turned off).
- **Icon size** follows the desktop's by default, with presets and a custom size per fence.
- **Previews** like Dolphin: file thumbnails and folders that show what is inside (can be turned off).
- **Tabs:** drag a fence's title bar onto another to stack them; switch with the tabs on the title bar.
- **Quick-hide:** Ctrl+middle-click on the desktop or Meta+Shift+D hides and shows every fence.
- **Sorting rules:** new desktop files go into a fence automatically by type, extension, name or
  MIME type; "Sort desktop now" applies them to existing icons. Nothing moves on disk.
- **Layouts:** save and restore named arrangements (everything, including icons), and Sector
  remembers where fences go for each monitor setup and switches automatically.

## How hiding works
Sector writes the names of fenced desktop items to `~/Desktop/.hidden`, which KDE's file
listing already honours. It only ever adds and removes its own lines; lines you wrote
yourself are kept. The installer sets Dolphin to show hidden files in `~/Desktop` only,
so fenced files stay visible (faded) there.

## Build
Needs Qt 6.6+, KF6 (KIO, Service, GlobalAccel, CoreAddons), Plasma (libplasma),
LayerShellQt and extra-cmake-modules.

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build
QT_QPA_PLATFORM=offscreen /usr/lib/qt6/bin/qmltestrunner -input tests/qml
```

## Install (per user, reversible)
```sh
tools/sector.sh install     # ~/.local, starts now and at login
tools/sector.sh update      # after rebuilding
tools/sector.sh uninstall   # shows every fenced icon again, removes Sector, keeps your fences
tools/sector.sh status
```
Fences are stored in `~/.config/sector/config.json`.

## Repository layout
- `src/core` – fence document (tabs, layouts), storage, geometry (snapping), sorting rules, `.hidden` handling
- `src/app` – the helper: layer-shell surfaces, D-Bus API (`io.github.kal_thor.sector`), menus
- `src/qml` – fence and desktop surfaces
- `src/desktopaction` – desktop mouse actions: Ctrl+right-click "Draw a fence", Ctrl+middle-click quick-hide
- `tests` – C++ and QML tests
- `native-desktop` – isolated KWin/Plasma test harness (`native-desktop/test.sh --integration`);
  also holds an earlier, retired Folder View derivative used by some of its checks
- `tools` – installer and live-test helpers (`SECTOR_VINPUT` overrides the bundled `vinput.py`)

## Licence
GPL-2.0-or-later; see `LICENSE`. Code under `native-desktop/vendor/plasma-desktop` comes from KDE's plasma-desktop and keeps its original licences (GPL-2.0-or-later / LGPL-2.0-or-later, texts in its `LICENSES/` folder).
