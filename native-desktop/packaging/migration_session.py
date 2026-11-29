#!/usr/bin/env python3
"""Stock → Sector → stock in an isolated host; never targets the real session."""
import json
import os
from pathlib import Path
import subprocess
import time

import migrate_config as migration
from position_session import HostSession


def main():
    host = HostSession()
    layouts = {}
    try:
        config = Path(os.environ['XDG_CONFIG_HOME']) / 'plasma-local.sector.testshell-appletsrc'
        assert config.parent.resolve().is_relative_to(host.home.parent.resolve())
        version = subprocess.check_output(['plasmashell', '--version'], text=True).strip().split()[-1]
        host.start_shell()
        assert host.record()['plugin'] == migration.STOCK
        host.add_migration_fixtures()
        baseline = host.configure_manual()
        # First prove stock can preserve its own fixture layout across a cold start.
        host.stop_shell()
        host.start_shell()
        host.assert_icons(baseline, 'stock-cold-baseline')
        time.sleep(2)
        layouts['stock'] = host.layout_snapshot()
        selected = [str(d['id']) for d in layouts['stock'] if d['type'] == migration.STOCK]
        assert len(selected) == 1
        host.stop_shell()
        original = config.read_bytes()

        def switch(label, source, target):
            before = config.read_bytes()
            manifest = config.with_name(label + '.json')
            options = dict(source_plugin=source, target_plugin=target, plasma_version=version,
                           backup=config.with_name(label + '.backup'), manifest=manifest)
            plan = migration.migrate(config, selected, **options)
            assert not plan['written'] and config.read_bytes() == before
            migration.migrate(config, selected, **options, write=True, offline=True,
                              expected_sha256=plan['original_sha256'])
            assert config.read_bytes() == migration.transform_config(before, selected,
                source_plugin=source, target_plugin=target, plasma_version=version)
            host.phases.append(label + '-plugin-only-bytes')
            return manifest

        manifest = switch('trial', migration.STOCK, migration.SECTOR)
        migration.rollback(config, manifest=manifest, write=True, offline=True)
        assert config.read_bytes() == original
        host.phases.append('backup-rollback-byte-identical')
        manifest = switch('migration', migration.STOCK, migration.SECTOR)
        host.start_shell()
        assert host.record()['plugin'] == migration.SECTOR
        host.assert_icons(baseline, 'sector-imports-stock-manual-positions')
        time.sleep(2)
        layouts['sector'] = host.layout_snapshot()
        expected = json.loads(json.dumps(layouts['stock']))
        for item in expected:
            if str(item['id']) in selected:
                item['type'] = migration.SECTOR
        assert layouts['sector'] == expected, json.dumps(layouts, indent=2)
        host.phases.append('wallpaper-widgets-panel-identities-preserved')
        host.lifecycle(baseline)
        assert host.layout_snapshot() == expected

        # Returning to stock must retain settings changed since migration, not
        # overwrite them with the original backup. Strict rollback must refuse.
        host.script('''var d=desktops()[0];d.currentConfigGroup=["General"];
            d.writeConfig("previews",true);d.reloadConfig();''')
        time.sleep(1)
        layouts['before_reverse'] = host.layout_snapshot()
        host.stop_shell()
        current = config.read_bytes()
        try:
            migration.rollback(config, manifest=manifest, write=True, offline=True)
        except migration.MigrationError:
            pass
        else:
            raise AssertionError('Strict backup rollback accepted newer runtime settings')
        assert config.read_bytes() == current
        host.phases.append('stale-backup-rollback-refused')
        switch('return-to-stock', migration.SECTOR, migration.STOCK)
        host.start_shell()
        assert host.record()['plugin'] == migration.STOCK
        host.assert_icons(baseline, 'stock-return-restores-all-manual-positions')
        time.sleep(2)
        layouts['returned_stock'] = host.layout_snapshot()
        expected = json.loads(json.dumps(layouts['before_reverse']))
        for item in expected:
            if str(item['id']) in selected:
                item['type'] = migration.STOCK
        assert layouts['returned_stock'] == expected, json.dumps(layouts, indent=2)
        host.phases.append('stock-return-retains-new-settings-and-widgets')
        (host.log.parent / 'migration-layouts.json').write_text(json.dumps(layouts, indent=2) + '\n')
        print('SECTOR_RESULT ' + json.dumps({'success': True, 'migration': host.phases,
            'runtimeVersion': version, 'containmentIds': selected}), flush=True)
    except Exception as error:
        print('SECTOR_RESULT ' + json.dumps({'success': False, 'migration': host.phases,
            'error': str(error)}), flush=True)
        raise
    finally:
        host.close()


if __name__ == '__main__':
    main()
