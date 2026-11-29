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

## Planned features (agreed 2026-11-28, not started)
- **Quick-hide:** double-click empty desktop hides/shows all fences and loose icons at once (toggle; option to turn off).
- **Sorting rules:** new desktop files go to a fence automatically by type, extension or name pattern (e.g. images → Pictures, `*.AppImage` → Tools). Rules are ordered; first match wins; nothing is moved on disk.
- **Layout snapshots:** save/restore named fence arrangements; switch automatically when the screen resolution or monitor setup changes.
- **Tabs:** stack several fences into one, with tabs on the title bar to switch between them.
