# Everyday-use validation and initial performance measurement

## Status

The full integration suite includes everyday checks and is green. **20 automated everyday checks pass**; the native-menu entry remains explicitly visual-only. Replacement file/folder dialogs have end-to-end accept/cancel coverage, including unchanged file contents and ownership persistence after a cold helper restart. Normal-observer idle cost is now measured in isolation. It is still not daily-use readiness: full native-menu parity, multiple monitors/activities, dynamic panel clearance and hardware responsiveness remain unverified.

All runs used private HOME/XDG directories, session bus and virtual KWin. Real appletsrc and shell PID stayed unchanged, preserved fixtures retained their fingerprints, and no private shell/helper/compositor/editor remained after cleanup. No installation, autostart or live desktop switch occurred.

## Reproduction and evidence

- `bash native-desktop/test.sh --integration`: green; `native-desktop/tests/evidence/41-picker-integration.log`. Includes 12 native CTest targets, 4 helper/core suites, **19 QML results**, package/migration tests and pointer/migration/everyday hosts.
- `python3 native-desktop/packaging/host_check.py --everyday`: green in `40-picker-path-selection.log` and the final integrated run (`41`). Final everyday evidence: `native-desktop/stage/host-bridge-everyday-1795236111648270818/evidence/`.
- Everyday details/screenshots: `native-desktop/stage/host-bridge-everyday-1795132748799862065/evidence/`.
- `python3 native-desktop/packaging/host_check.py --performance`: green with observer enabled/disabled comparisons; `native-desktop/tests/evidence/42-observer-performance.log`.
- Current benchmark samples: `native-desktop/stage/host-bridge-performance-1795236373610401504/evidence/performance-samples.json` (12 samples).

The interrupted worker had written and run its tests before being rate-limited. Its original checks were independently reviewed and rerun successfully (`30-resume-everyday.log`) before adding ordinary file/folder dispatch checks.

## Verified behavior

- Real pointer transfer of a folder and desktop launcher symlink into a fence and back. Lexical symlink identity, target identity and nested folder content remain unchanged.
- Launcher double-click from fence and loose desktop executes a harmless private marker command exactly once.
- Ordinary text-file and folder opening from fence and desktop reaches a harmless private MIME handler exactly once with the correct target. This verifies dispatch, not a real editor/file manager's complete UX.
- Loose-desktop keyboard selection and F2 rename work. Rename preserves file identity/content.
- External rename of a claimed file creates the new loose icon; external deletion removes the underlying entry. Both retain the old fence reference: there is **no automatic rename tracking or dead-reference cleanup**. These checks assert the observed filesystem/native-model behavior, not automatic repair.
- Preserved fixtures remain intact.
- Missing-item Enter → replacement file/folder button → actual KDE picker → Open/Cancel is automated. Buttons receive private-compositor pointer input; a private AT-SPI connection focuses and fills the Name field with a fixture path containing spaces. Accept updates the reference and suppresses the loose icon; cold helper restart retains the assignment. Cancel keeps the missing reference. File/folder fingerprints remain unchanged. Screenshots of both picker layouts were reviewed. This does not cover every picker interaction (directory-tree navigation, invalid input, or conflict-warning UI).
- Native loose-file context menu was visually inspected: Open With, Cut, Copy, Rename, Move to Trash, Properties and other standard actions appear. The automated result deliberately remains `untested` because it does not machine-assert menu contents. This visual review does not verify every menu action.

## Remaining gaps and failures

1. **Text-opening blocker is fixed.** Correction to the earlier report: the captured obstruction was an application chooser listing Kate, not proof that Kate had opened the fixture. Direct KIO dispatch reached the handler, whereas the helper's Qt/portal path opened a chooser even after registration. Controller now uses KIO::OpenUrlJob for ordinary files/folders and Show containing folder, with native UI delegation, error reporting and executable running explicitly disabled. The existing separate launcher trust-confirmation branch is unchanged. KF6::KIOWidgets is now an explicit helper dependency. The tests do not click through a chooser or retry a failed launch to pass.
2. **Fence keyboard support now exists and passes real-input checks.** The layer surface uses OnDemand keyboard interactivity. Click selects an item; arrows, Home/End, Enter, F2, Menu and Escape work in QML tests. In the isolated compositor, click → Right Arrow → Enter opened the second item once, and F2 renamed the original file. The old unrelated key `right-key` desktop test still passes, and helper startup/hover did not move native desktop focus. Selection/focus also keeps an auto-hide fence open. Unit tests cover keyboard behavior, but real input does not exercise Home/End/Menu/Escape.
3. **Rename is an explicit file operation.** `RenameItem` accepts only owned items, simple names, no overwrite, no locked affected fence and no non-owned duplicate. It saves the new reference state before the rename, rolls back the filesystem if the save fails, updates nested references for renamed folders, and preserves symlinks/content. Real F2 retained ownership/suppression across a cold helper restart.
4. **Missing references remain explicit.** External rename/deletion still does not auto-reconcile. Double-click/Enter on a missing tile opens a wrapped, readable action dialog with Open/Rename disabled and file/folder replacement plus remove-reference actions. `RepairItem` requires an unlocked owned reference, existing replacement and no duplicate desktop ownership. Public repair/remove and actual picker accept/cancel paths are tested. Ownership-conflict refusal is unit-tested, not yet driven through the picker warning UI. The helper menu remains a custom action dialog, not complete native-menu parity.
5. Multiple monitors/activities, fractional scaling, dynamic panel-clearance behavior and real hardware responsiveness remain unverified. Observer idle measurements below do not exercise panel movement/visibility changes.

## Harness issue corrected

The worker initially put launchers in private HOME/.local/share/applications and changed XDG_DATA_DIRS only in the driver. The bus/portal, started earlier, did not inherit that change. Fixtures now use the shared XDG_DATA_HOME/applications, with both update-desktop-database and kbuildsycoca6. Tests assert the handler is GIO's default and a recommended text/plain application. Registration alone did not remove the chooser; a private portal restart also did not help and was removed. Failed investigations are retained in `33-opening-*.log`.

Selection changes no longer trigger full software screenshots during a double-click; state probes still record them. Returned icon coordinates are re-read after layout polish. The first native-opening run still had a loose-launcher miss; after removing selection-only screenshot work, three standalone runs and the final combined run passed. Keep those failed trials rather than claiming every historical trial passed. Failure screenshots remain enabled.

Picker-harness failures are retained in `40-picker-{first,private-a11y,registry-env,coordinates}.log`. The distribution's accessibility launcher requires a systemd user manager absent from the private host; the test now starts a private dbus-daemon accessibility bus and passes its address to both helper and activated registry. Wayland client-side global coordinates do not locate the real window, so clicks combine AT-SPI-relative coordinates with a read-only probe of the private KWin client geometry. Folder pickers initially focus Open, not Name; the test explicitly focuses the filename field. None of these required a production-code change or access to the real accessibility bus.

## Historical performance (observer disabled)

Nine samples: three rotated-order repetitions each of stock, Sector containment alone, and Sector plus three visible fences holding 30 of 66 desktop entries. Four-second settle and eight-second idle windows; readiness instrumentation stops after its first observation. The final run was performed without another test host running concurrently.

| Case | Median shell + helper PSS | Median idle CPU, one core |
| --- | ---: | ---: |
| Stock | 67.40 MiB | 0.000% |
| Sector containment only | 68.03 MiB | 0.000% |
| Sector + three fences | 88.96 MiB | 0.125% |

After adding native opening/KIOWidgets, the repeated nine-sample run measured stock **67.34 MiB**, Sector containment **68.09 MiB**, Sector+helper **89.12 MiB**, for **21.79 MiB** additional PSS and **0.250%** median idle CPU on one core. Same limited scope and short windows; do not interpret the small CPU difference as a statistically established regression. New samples: `native-desktop/stage/host-bridge-performance-1795136518282087868/evidence/performance-samples.json`.

Observed additional proportional memory for the full tested setup: **21.56 MiB** over stock. Zero CPU here means no accounted ticks during that short window, not literally no possible work.

Limits: single 1024×768 virtual/software-rendered output; only shell/helper process accounting, excluding compositor/GPU/portal cost; helper runs with `--no-observer`. Stock runtime is 6.8.3 and vendored source is 6.8.2. These are encouraging preliminary measurements, not production-wide resource guarantees. Startup samples use coarse readiness polling, warm system caches and unequal loose-icon counts; do not market the lower Sector timing as a startup speedup.

## Current observer-enabled idle measurement

`42-observer-performance.log` passes all 12 samples: three cyclic-order repetitions of each case, four-second settling and eight-second idle windows, 66 desktop entries and three fences holding 30 entries. No other test host ran concurrently.

| Case | Median shell + helper PSS | Median idle CPU, one core |
| --- | ---: | ---: |
| Stock | 63.65 MiB | 0.000% |
| Sector containment only | 64.42 MiB | 0.125% |
| Sector + helper, observer disabled | 84.97 MiB | 0.125% |
| Sector + helper, normal observer enabled | 85.55 MiB | 0.250% |

Normal-observer shell/helper PSS is **21.90 MiB above stock**, and **0.58 MiB above the observer-disabled case** in this run. Small idle CPU differences are a few scheduler-accounted ticks, not a proven performance regression. The private KWin's measured median idle CPU was zero for every case; adding it therefore leaves the displayed CPU medians unchanged. Zero means no accounted ticks in the short sample, not a guarantee of zero work.

The normal observer script was loaded in all three enabled samples, emitted three real KWin → helper `PanelGeometry` calls before each measurement, and unloaded after each case. The callback monitor was stopped before settling. All shell/helper/monitor cleanup checks and real-session/fixture guards passed; only the original shell/compositor remained after the outer host exited.

**Limits:** no panel fixture, so this measures the enabled observer at idle, not panel-movement handling or dynamic clearance. KWin denies access to `smaps_rollup`; compositor memory and combined PSS are explicitly null rather than invented or zero-filled (`42-observer-performance-first.log` preserves that discovery). CPU is measured for KWin, memory only for shell/helper. Single virtual software-rendered output, no GPU/portal/bus-service/whole-session accounting. Three rotations are not perfectly balanced across four slots. Do not compare the absolute PSS figures across old runs as a speedup, or extrapolate coarse startup timings to real hardware.

## Next work

Validate live panel clearance and broaden monitor/activity/scaling coverage; decide whether the custom item dialog needs a fuller native-style menu. Missing-reference policy remains explicit: no silent deletion or guessed reassignment. Continue to require explicit approval before any actual desktop installation/switch.

## Multi-output, scaling and panel clearance (isolated)

Evidence: `native-desktop/tests/evidence/45-displays-mask-commit.log`, `45-panels-with-mask-fix.log`, full suite `45-full-displays-panels.log` (exit 0).

- Two virtual outputs at 1.0x, 1.25x and 1.5x: edge reveal/hide works on both; disabling an output moves its fence to the remaining screen; re-enabling restores it; a cold helper restart restores each fence to its own output. Saved layout unchanged.
- Real Plasma panel on top/right/bottom/left, attached, floating at 40 px and 80 px, plus removal and recreation: fence bounds stay clear of the KWin panel rectangle; reveal and re-hide pass (31 checks pass, 0 fail).
- Bug found and fixed: `Controller::updateMask` did not commit the Wayland input region after a mask-only change (`src/app/controller.cpp`), so reveal failed after scale or panel changes. Fixed with `update()` when the mask changes.
- Auto-hide panels (chosen: option A, always reserve the panel's space). KWin keeps an auto-hidden panel in `windowList()` with `hidden=true` and its full shown frame; `panels.js` used to skip hidden docks, so a docked fence expanded under the panel. The filter was removed. `autohide-reserved` (bottom, 44 px): fence bottom stays at 724 when shown, hidden, re-hidden and after a cold helper restart while hidden, then returns to 768 after removal. The red run (`46-autohide-red.log`) failed at 768 before the fix. Full `--panels`: 32 pass, 0 fail, 1 untested (`46-panels-with-autohide.log`).
- Untested: the actual slide-in when the pointer hits the edge (`autohide-edge-reveal`). Three fake-input edge strategies did not trigger KWin's reveal in the virtual compositor; this needs a check on the real desktop. "Windows can cover" / dodge modes were not tested. Also untested: multiple fences per output in the panel test, hardware displays, activities, native-menu parity.
- Everything ran in the private compositor; the real desktop was unchanged.
