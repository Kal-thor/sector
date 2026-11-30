# Agreed requirements

## Product and integration
- KDE Plasma desktop applet experience; desktop-only, behind normal application windows.
- No always-on-top fence, taskbar entry, or hover focus stealing.
- Preserve the existing desktop layout. Option 2 is now approved: a separately named Folder View derivative, with stock KDE retained. Any switch must preserve wallpaper/widgets/positions and have verified rollback; prototype in isolation first.
- Working project `~/Projects/sector`; publishing and final branding deferred.

## Fence containers
- Multiple movable, resizable, semi-transparent rectangles.
- Editable title bar; rename, lock, roll up/minimize, close.
- Roll-up and edge hiding are separate states.
- Files, folders, and .desktop launcher drops.
- Automatic grid alignment and wrapping.
- Right-click menus and reachable settings.

## Priority: edge auto-hide
- All four screen edges; proximity snapping and explicit docking toggle.
- Configurable snap threshold, handle thickness and length; default thickness 8 logical px.
- Smooth reveal/retract animation, Qt InOutQuad easing.
- Hover or click reveal; drag-hover reveal for incoming items.
- Configurable leave grace timer; re-entry cancels pending hide.
- Renaming, menus, active drag and resize suppress premature hide.
- Hidden body must not block desktop clicks, selection or drops.
- Resolve panels/corner conflicts explicitly; avoid panels by default.

## Contents and safety
- Updated target: Windows-style desktop grouping, not duplicate visible references. Assigning a loose desktop item to a fence removes its loose icon; moving between fences changes ownership; releasing it or removing the fence returns its icon to the desktop. Underlying Desktop files stay in place.
- Non-desktop sources remain reference-only until explicit Move/Copy/Link or folder-backed behavior is agreed; never silently move originals.
- Public Plasma filename-filter prototype is only partially suitable (spaces, case collisions, user-filter conflicts); general grouping is not enabled yet. See `spikes/003-desktop-grouping/README.md`.
- Native integration audit found no supported exact-entry ownership hook in unchanged Plasma 6.8.2. The approved solution is a minimally modified separately named Folder View derivative (option 2), rather than patching installed Plasma or writing a from-scratch icon renderer. See `native-desktop/` and `spikes/004-native-integration/README.md`.
- Closing a fence never deletes its underlying files.
- Broken references remain repairable/removable.
- Optional folder-backed mode for real directory contents, explicit copy/move operations.

## Appearance
- Follow global theme enabled by default: theme colors, system fonts, current icon theme.
- Live response to system theme changes.
- Opacity independently configurable.
- Per-fence custom styling and Reset to global theme.
- Live color-scheme switching verified; custom-colour fences remain unchanged.

## Persistence
- `~/.config/sector/config.json` as authoritative versioned document.
- Stable fence IDs, title, item URLs, monitor identity, expanded geometry, docking edge, handle position, lock and roll-up state, appearance.
- Keep expanded geometry separate from temporary animation geometry.
- Atomic writes, last-known-good backup, debounced saves.
- Startup / plasmashell reload restoration.
- Disconnected-monitor recovery and fractional-scale handling.

## First milestone gate
A live single-fence prototype must pass four-edge reveal/hide, click-through of hidden regions, desktop-only stacking, and host layout cooperation before content features are built. The first implementation currently fails click-through in the Plasma shell, despite passing standalone QML tests.

## Planned features (agreed 2026-11-28; all four built 2026-11-29)
- **Quick-hide (built 2026-11-29):** Ctrl+middle-click on the empty desktop or Meta+Shift+D hides/shows every sector (setting `quickHide`, on by default; not saved, so a restart shows them). Double-click isn't possible on the stock desktop (no hook; mouse-action plugins fire on press). Loose icons are NOT hidden: spike `--quickhide-icons` showed hand-placed icons come back in the first free cells, and writing the saved `positions` back via Plasma scripting is ignored until a plasmashell restart.
- **Sorting rules (built 2026-11-29):** new desktop files go to a sector automatically by type preset (images, videos, audio, documents, archives, apps, code, folders), extension, name pattern or MIME type. Rules are ordered; first enabled match wins; only open, unlocked shortcut sectors are targets (nothing is moved on disk); in-progress downloads and hidden files are skipped. "Sort desktop now" applies the rules to existing loose icons, except ones the user hid in `.hidden` themselves.
- **Layout snapshots (built 2026-11-29):** named snapshots save and restore everything (sectors, positions, looks, icons); restoring keeps the previous state as "Before last restore". Separately, Sector remembers the layout per monitor setup (outputs + resolution + position) and switches automatically (setting `layoutPerSetup`, on by default); that switch only moves/shows sectors, it never changes their icons.
- **Tabs (built 2026-11-29):** drag a sector's title bar onto another's (target title bar highlights; the dragged one turns see-through) or use the menu "Add as tab to ▸" / "Detach tab". Tabs on the title bar switch; right-click a tab for its own menu. A stack moves, resizes, docks, rolls up, closes and locks as one and uses the host's looks; each tab keeps its own name, icons, folder and icon size. Icons of tabs not shown stay hidden from the desktop.
