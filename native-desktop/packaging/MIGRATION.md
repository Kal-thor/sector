# Offline containment migration (development only)

Nothing installs Sector, changes the running desktop, stops Plasma, or starts the helper automatically. **Do not apply this to the real desktop without explicit approval and a separately prepared installation.**

## What is verified

`bash native-desktop/test.sh --integration` runs a private KWin/Plasma session with its own HOME/XDG directories and bus. Its migration scenario:

- Starts the installed stock Folder View module, with instrumentation only in a disposable copy of its QML.
- Creates a wallpaper setting, desktop clock, panel/clock, and manually placed icons.
- Stops only that private shell, changes the selected containment's plugin value, and proves immediate backup rollback is byte-identical.
- Boots Sector with the same config and checks icon coordinates, wallpaper, widget IDs/types/geometry, and panel identity.
- Exercises assignment, close/reopen, helper crash/restart, and cold shell restart while icons are assigned.
- Changes a setting, verifies stale-backup rollback is refused, then returns to stock by transforming the current config. New settings and all icon positions survive.

The vendored native source remains pinned to 6.8.2; this scenario also passed on installed Plasma 6.8.3. The config tool accepts only those two explicit versions. This is single-output/single-activity coverage, not general compatibility certification.

## Two different recovery operations

1. **Exact backup rollback:** restores the original bytes only if both the backup and current target match the checksummed manifest. Any subsequent config change causes refusal.
2. **Return to stock:** performs a new migration in the opposite direction on the current config. This preserves settings added since migration and creates a fresh backup. Stop the helper before returning to stock; stock Folder View does not understand Sector ownership.

## API and CLI

`migrate_config.py` defaults to a dry run. `--config`, `--backup`, and `--manifest` must be explicit absolute canonical paths; recovery artifacts must be fresh siblings of the config. Containment IDs are explicit and repeatable. Only the selected top-level desktop plugin values change; wallpaper, widgets, panels, positions, line endings, and unrelated bytes are not reserialized.

Example **dry run**, with paths replaced by the chosen offline config:

```sh
python3 native-desktop/packaging/migrate_config.py migrate \
  --config /absolute/appletsrc --containment-id 1 \
  --source-plugin org.kde.plasma.folder --target-plugin local.sector.desktop \
  --plasma-version 6.8.3 \
  --backup /absolute/original.backup --manifest /absolute/migration.json
```

Applying additionally requires `--write --offline --expected-sha256` with the reviewed `original_sha256` from the dry run. Never reuse/overwrite old recovery paths.

For backup rollback, use the `rollback` subcommand with `--config` and `--manifest` (still dry-run by default). For return to stock, swap `--source-plugin`/`--target-plugin` and choose new recovery paths.

## Offline boundary

The tool queries `org.kde.plasmashell` on the explicitly supplied `DBUS_SESSION_BUS_ADDRESS`, without activation. It refuses writes while that bus has a shell owner or ownership cannot be established. **The caller must supply the target session's bus**, not an unrelated private bus to evade the guard. Keep the session and editors quiescent: directory locks coordinate this tool, not arbitrary external editors, and cannot eliminate the final check/rename race.

Writes use exclusive checksummed backups, atomic replacement, stale-content checks, and read-back verification. Partial-failure artifacts are retained for recovery, not silently overwritten on retry.
