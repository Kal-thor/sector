# Sector native desktop — isolated prototype

A separately named derivative of KDE Folder View, **not a new desktop environment**. Stock Plasma packages remain untouched. This directory is standalone and does not change the existing fence helper's build.

## Current milestone
- KDE Folder View source pinned to Plasma **v6.8.2**, commit `3a67a04b656bda45b2c175b5f12bb7e4222d5026`.
- Package: `local.sector.desktop` (Sector Desktop — Development).
- Compiled module: `local.sector.folder`; its implementation symbols are hidden to avoid collisions with stock Folder View in the same process.
- Upstream authors, SPDX headers and licenses retained. Generated package metadata identifies it as an unofficial development derivative.
- Native FolderModel accepts transient exact `excludedUrls`, now bound to helper assignments through an event-driven, view-scoped `AssignmentBridge`. Helper loss/error/disable clears claims; stale replies are ignored. No helper polling or activation.
- No filesystem move, deletion, rename, `.hidden` file, case-folding or symlink-target canonicalization is used for grouping.
- Existing filename/MIME filters compose with exclusions rather than being overwritten.

## Verified in the actual host, in isolation
`packaging/host_check.py` runs a disposable KWin/Plasma session with its own HOME, XDG directories, runtime and bus. The real desktop is not switched.

The built Sector module successfully:
1. Listed six fixture entries in native Folder View.
2. Excluded exactly `Sector Notes.txt`, `literal[1]*?.txt`, and `Link.desktop`.
3. Kept `sector notes.txt`, `SectorXNotes.txt`, and the symlink's `target.txt` visible.
4. Selected an unexcluded entry through the native model API.
5. Restored all six entries after releasing exclusions.

Screenshots inspected and exact model rows asserted. Fixture inode, size, mtime, SHA-256 and symlink identity were unchanged. The real Plasma bus-owner PID and desktop configuration hash stayed unchanged. Evidence lives under `stage/host-sector-*/evidence/`.

The `--pointer` host test additionally runs the real helper, verifies close/reopen/remove, kills it to prove immediate restoration, and restarts it to reapply persisted claims. Native pointer drags of the space-named text fixture pass desktop→fence, fence→desktop, fence→fence and release after transfer. Files stay unchanged.

The `--migration` host starts installed stock Folder View, creates manually placed icons, wallpaper, a desktop clock and a panel/clock, then migrates its private offline config to Sector and back. Original icon coordinates and widget identities/geometry survive assignments and cold shell/helper restarts. Exact backup rollback and safe reverse migration are separately tested: an old backup cannot overwrite newer settings. See `packaging/MIGRATION.md`. Native tests also cover reserved cells, all-icons-excluded cold restore, and genuine deletion cleanup.

## Build and test — no installation

```sh
bash native-desktop/test.sh          # C++/QML-module and packaging checks
bash native-desktop/test.sh --host   # also exercise the isolated Plasma host
bash native-desktop/test.sh --integration # helper/QML + pointer lifecycle + stock/Sector migration
```

The current integration suite passes **12/12 native CTest targets**, **4 helper/core suites**, **17 QML results**, **2 package tests**, **21 migration tests**, **16 pointer/lifecycle phases** and **19 migration/position phases**. C++ tests use disposable HOME/XDG/private buses. Final combined run: `tests/evidence/27-full-position-migration.log`; migration host: `stage/host-bridge-migration-1795098815797028326/evidence/`. Runtime is Plasma **6.8.3**, while vendor source remains pinned to **6.8.2**. The migration tool allows those two tested config versions only. Earlier milestone evidence is retained.

Pointer testing uses `tests/isolated-pointer.c` and vendored `tests/fake-input.xml` from KDE plasma-wayland-protocols v1.20.0 (SPDX license retained). `host_check.py --pointer` builds this test-only client with `cc`, `pkg-config wayland-client`, and `wayland-scanner`; it refuses non-disposable HOME/socket names. Python Gio is needed for the private-session driver. No uinput/real-session injection is used.

Host screenshots and `result.json` are stored in a unique run directory. The baseline comparison is available with `python3 native-desktop/packaging/host_check.py --baseline` after package preparation. The custom module import defaults to `build/qml`.

## Keep the difference from KDE small
`vendor/plasma-desktop/containments/desktop/package` retains upstream QML. `packaging/prepare_package.py` applies ID/import substitutions and a guarded AssignmentBridge binding injection into project-local `stage/`, rejects external destinations, and never overwrites the stock package. Most new code is in Sector-owned `src/`; native drag/exclusion changes stay in FolderModel and position reservation/deletion cleanup in Positioner. Upstream delta currently covers nine modified vendor files; new sources and generated bindings are additional maintained code.

`python3 native-desktop/packaging/upstream_delta.py` compares every vendored file with the **pinned commit**, not a moving maintenance branch. It writes `tests/evidence/upstream-v6.8.2.patch` and `upstream-delta.json` so future merges have an exact change inventory. The scratch upstream checkout must retain the v6.8.2 tag. The older `vendor-vs-upstream.diff` used branch HEAD and includes unrelated upstream release differences; do not use that older file as the patch to maintain.

## Remaining before daily use
- Assignment and disconnect recovery are implemented; extend activity/monitor and stale-owner stress coverage.
- Extend the verified single-output manual-position recovery to monitor/activity and scale changes.
- Drag-back/transfer and launcher-entry MIME are implemented; expand pointer testing to launcher symlinks/folders, and decide legacy duplicate-reference migration, repair and external rename/deletion behavior.
- Verify native menus, keyboard/mouse interaction, multiple monitors, activity changes and panel cooperation with the new integration.
- Benchmark memory/idle CPU against stock; no lightweight-performance claim has been measured yet.
- Migration/rollback is verified in isolation; obtain approval and prepare an offline installation/recovery procedure before switching the real desktop.

Nothing here is installed, autostarted or selected as the user's desktop. Do not run a system install or switch containment as part of a test.
