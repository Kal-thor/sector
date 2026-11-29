# M1 live test log

Isolated data file: `evidence/m1/config.json` (not `~/.config/sector`). Helper launch:
`build/src/app/sector --fences-file evidence/m1/config.json`.

## Verified
- Automated: 4 C++ suites + 12 QML tests pass (`tools/test.sh`).
- Drop from Plasma Folder View stores a reference; source file unchanged; drop persists across helper restart.
- Dropped URLs with spaces are normalized to encoded form (regression test `acceptsUrlsAsQmlDropsDeliverThem`).
- Title bar: roll up, lock (blocks move), close keeps references, reopen from Settings.
- Fence settings dialog: rename + custom colour saved.
- Follow global theme: live switch to BreezeLight recolours theme-following fence only; custom-colour fence unchanged; original scheme restored (`tools/theme_live_check.py`, `theme-*.png`).
- Dock left by dragging to the edge collapses to the handle.

## Resumed live verification
- Input control: launcher opens before and after the complete pass. Previous session-wide input failure no longer reproduces; its root cause remains unconfirmed.
- `tools/edges_live_check.py --selection`: all four edges visually pass hover reveal and delayed re-hide under persistent Show Desktop.
- Desktop rubber-band selection is visible inside the hidden former body at all four edges (`edge-*-selection.png`).
- Bottom handle is above the measured panel top (1034); corrected harness hover coordinate to y=1030, not 1038 inside the panel.
- Original test document restored and checked for equality by the harness. Two fences tested on one 1920×1080 output.
- Current automated suite: 4 C++ suites, 12 QML test results, all passing.

## Drag-hover and restart checks
- `tools/drag_hover_live_check.py`: actual Folder View file drag reveals the hidden left-edge fence and drops a reference. The source SHA-256, inode, size and mtime remain unchanged.
- First attempt revealed but did not store the drop. Three subsequent attempts passed (one with temporary logging, two after removing it). At that stage no functional app change was made. The later matrix below reproduced and fixed the missed-drop path.
- `tools/restart_live_check.py`: helper survives a real `systemctl --user restart plasma-plasmashell`; complete document equality is asserted. Desktop/panel widget IDs and types are unchanged.
- Helper is then quit and started from disk. All three test fence records restore exactly: title, geometry, screen, dock, references, lock, roll-up, closed state, appearance and global settings.
- Screenshots after each restart show the left fence revealing with its stored file, the second fence rolled up/locked and the closed third fence absent.
- Input-control launcher opens at the end; helper stopped; Plasma active. Only `evidence/recovery/config.json` used for these checks.
- Evidence: `evidence/recovery/drag-*.png`, `restart-*.png`, `*-result.json`.

## Native drop reliability matrix
- Root symptom captured in `evidence/drop-matrix/trace1-file.log`: `Failed retrieving files, falling back to uris`, followed by an opaque token instead of a local URL. Core safely rejected it.
- Earlier logging of `drag.urls` in onEntered masked the problem by reading the offer early. Fix: snapshot URLs while entering the drag, consume only this snapshot on drop, clear on exit/new enter/drop; never retrieve the portal data again at drop time.
- Regression RED verifies the old handler stores the expired token instead of the URL. GREEN and additional tests cover cancellation, move-only rejection, single-use snapshots, and locking mid-drag.
- Post-fix runs `fixed1` and `fixed2`: 24 consecutive native drops pass, covering file/folder/launcher on all four edges. Both 12-image montages visually confirm reveal while dragging; disk JSON matches live state after every drop.
- Source file and launcher hashes/inode/size/mtime are unchanged; folder recursive metadata inventory is unchanged. Launchers are not executed.
- Retained pre-fix failed trials: folder-preview dwell prevented one drag from starting; desktop launcher symlink resolved to `/usr/share/applications` (test expectation corrected); uninstrumented file and later traced file drops exposed the portal failure.
- Corrected test gestures avoid folder-preview dwell. `tools/drop_matrix.py` preserves each run separately, appends raw results and stops on failure. `results.jsonl` intentionally retains failed pre-fix trials; use the fixed run IDs for post-fix totals.
- All 4 C++ suites and 12 QML results pass. Final launcher click verifies input; helper stopped and no installation enabled.

## Not yet verified
- Click reveal, multi-monitor, fractional scale, dynamic panel tracking.
- Normal-window stacking/focus for this full-screen multi-fence build (earlier spike verified these separately).
- No installation or autostart enabled.
