"""Offline migration tests; all writes are disposable stage fixtures."""
import importlib.util
from pathlib import Path
import unittest

MODULE = Path(__file__).with_name('migrate_config.py')
STOCK = 'org.kde.plasma.folder'
SECTOR = 'local.sector.desktop'
FIXTURE = (b'# untouched\r\n[Containments][1]\r\nformfactor=0\r\nlocation=0\r\n'
           b'plugin = org.kde.plasma.folder  \r\nwallpaperplugin=org.kde.image\r\n'
           b'[Containments][1][Configuration][General]\r\npositions=abc\\n42,7\r\n'
           b'[Containments][1][Applets][7]\r\nplugin=clock\r\n'
           b'[Containments][2]\r\nformfactor=0\r\nlocation=0\r\nplugin=org.kde.plasma.folder\r\n'
           b'[Containments][9]\r\nformfactor=2\r\nlocation=4\r\nplugin=org.kde.panel')


def load():
    spec = importlib.util.spec_from_file_location('migrate_config', MODULE)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class TransformTests(unittest.TestCase):
    def test_current_patch_release(self):
        m = load()
        result = m.transform_config(FIXTURE, ['1'], source_plugin=STOCK,
                                    target_plugin=SECTOR, plasma_version='6.8.3')
        self.assertEqual(result, FIXTURE.replace(STOCK.encode(), SECTOR.encode(), 1))

    def test_only_chosen_plugin_bytes_change(self):
        self.assertTrue(MODULE.exists(), 'migration implementation missing')
        m = load()
        result = m.transform_config(FIXTURE, ['1'], source_plugin=STOCK,
                                    target_plugin=SECTOR, plasma_version='6.8.2')
        self.assertEqual(result, FIXTURE.replace(STOCK.encode(), SECTOR.encode(), 1))
        self.assertEqual(m.transform_config(result, ['1'], source_plugin=SECTOR,
                                           target_plugin=STOCK, plasma_version='6.8.2'), FIXTURE)


class FileTests(unittest.TestCase):
    def setUp(self):
        import tempfile
        from unittest.mock import patch
        self.m = load()
        stage = MODULE.parents[1] / 'stage'
        self.tmp = tempfile.TemporaryDirectory(prefix='migration-unit-', dir=stage)
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.config = self.root / 'appletsrc'
        self.config.write_bytes(FIXTURE)
        self.backup = self.root / 'original'
        self.manifest = self.root / 'manifest.json'
        self.guard = patch.object(self.m, 'assert_offline', create=True)
        self.guard.start()
        self.addCleanup(self.guard.stop)

    def migrate(self, **overrides):
        options = dict(containment_ids=['1'], source_plugin=STOCK,
                       target_plugin=SECTOR, plasma_version='6.8.2',
                       backup=self.backup, manifest=self.manifest,
                       expected_sha256=self.m.sha256(FIXTURE), offline=True)
        options.update(overrides)
        return self.m.migrate(self.config, **options)

    def test_dry_run_then_apply_and_rollback(self):
        self.assertTrue(hasattr(self.m, 'migrate'), 'file migration API missing')
        result = self.migrate()
        self.assertFalse(result['written'])
        self.assertEqual(self.config.read_bytes(), FIXTURE)
        self.assertFalse(self.backup.exists())
        result = self.migrate(write=True)
        self.assertTrue(result['written'])
        self.assertEqual(self.backup.read_bytes(), FIXTURE)
        self.assertEqual(self.config.read_bytes(), FIXTURE.replace(STOCK.encode(), SECTOR.encode(), 1))
        self.m.rollback(self.config, manifest=self.manifest)
        self.assertNotEqual(self.config.read_bytes(), FIXTURE)
        self.m.rollback(self.config, manifest=self.manifest, write=True, offline=True)
        self.assertEqual(self.config.read_bytes(), FIXTURE)


class SafetyTests(FileTests):
    def test_rejects_invalid_transform_inputs(self):
        cases = [dict(containment_ids=[]), dict(containment_ids=['1', '1']),
                 dict(containment_ids=['01']), dict(containment_ids=['9']),
                 dict(containment_ids=['999']), dict(plasma_version='6.9.0'),
                 dict(source_plugin='other'), dict(target_plugin=STOCK)]
        defaults = dict(containment_ids=['1'], source_plugin=STOCK,
                        target_plugin=SECTOR, plasma_version='6.8.2')
        for change in cases:
            with self.subTest(change=change), self.assertRaises(self.m.MigrationError):
                self.m.transform_config(FIXTURE, **(defaults | change))
        malformed = [FIXTURE + b'\n[Containments][1]\n', FIXTURE + b'\x00',
                     FIXTURE.replace(b'plugin = ', b'plugin[$i] = '),
                     FIXTURE.replace(b'formfactor=0', b'formfactor=0\r\nformfactor=0', 1),
                     FIXTURE + b'\n[bad\n', FIXTURE + b'\nnot a key\n',
                     FIXTURE + b'\ninvalid=\xff', FIXTURE.replace(b'[1]', b'[01]', 1)]
        for data in malformed:
            with self.subTest(data=data), self.assertRaises(self.m.MigrationError):
                self.m.transform_config(data, **defaults)

    def test_stale_hash_and_missing_offline_refused(self):
        for options in [dict(expected_sha256='0'*64), dict(offline=False), dict(expected_sha256=None)]:
            with self.subTest(options=options), self.assertRaises(self.m.MigrationError):
                self.migrate(write=True, **options)
        self.assertEqual(self.config.read_bytes(), FIXTURE)
        self.assertFalse(self.backup.exists())

    def test_backup_or_manifest_never_overwritten(self):
        for path in (self.backup, self.manifest):
            path.write_bytes(b'keep')
            with self.assertRaises(self.m.MigrationError):
                self.migrate(write=True)
            self.assertEqual(path.read_bytes(), b'keep')
            path.unlink()
        self.assertEqual(self.config.read_bytes(), FIXTURE)

    def test_running_shell_refused_before_backup(self):
        self.m.assert_offline.side_effect = self.m.MigrationError('plasmashell is running')
        with self.assertRaises(self.m.MigrationError):
            self.migrate(write=True)
        self.assertFalse(self.backup.exists())

    def test_concurrent_edit_preserved(self):
        def edit():
            if self.backup.exists():
                self.config.write_bytes(FIXTURE + b'\n# newer edit\n')
        self.m.assert_offline.side_effect = edit
        with self.assertRaises(self.m.MigrationError):
            self.migrate(write=True)
        self.assertTrue(self.config.read_bytes().endswith(b'# newer edit\n'))
        self.assertEqual(self.backup.read_bytes(), FIXTURE)

    def test_rollback_rejects_newer_target(self):
        self.migrate(write=True)
        newer = self.config.read_bytes() + b'\n# user edit\n'
        self.config.write_bytes(newer)
        with self.assertRaises(self.m.MigrationError):
            self.m.rollback(self.config, manifest=self.manifest, write=True, offline=True)
        self.assertEqual(self.config.read_bytes(), newer)

    def test_rollback_rejects_corrupt_backup(self):
        self.migrate(write=True)
        self.backup.write_bytes(b'bad')
        target = self.config.read_bytes()
        with self.assertRaises(self.m.MigrationError):
            self.m.rollback(self.config, manifest=self.manifest, write=True, offline=True)
        self.assertEqual(self.config.read_bytes(), target)

    def test_rollback_rejects_manifest_version(self):
        import json
        self.migrate(write=True)
        record = json.loads(self.manifest.read_bytes())
        record['schema_version'] = 2
        self.manifest.write_text(json.dumps(record))
        with self.assertRaises(self.m.MigrationError):
            self.m.rollback(self.config, manifest=self.manifest)

    def test_symlink_and_relative_paths_rejected(self):
        alias = self.root / 'alias'
        alias.symlink_to(self.config)
        for path in (alias, Path('appletsrc')):
            with self.assertRaises(self.m.MigrationError):
                self.m.migrate(path, ['1'], source_plugin=STOCK, target_plugin=SECTOR,
                               plasma_version='6.8.2', backup=self.backup, manifest=self.manifest)

    def test_read_accepts_access_time_update(self):
        import os
        from unittest.mock import patch
        from types import SimpleNamespace
        info = self.config.stat()
        changed = SimpleNamespace(**{name: getattr(info, name) for name in dir(info) if name.startswith('st_')})
        changed.st_atime += 1
        with patch.object(self.m.os, 'fstat', side_effect=[info, changed]):
            self.assertEqual(self.m._read(self.config)[0], FIXTURE)

    def test_old_access_time_is_not_a_concurrent_edit(self):
        import os
        os.utime(self.config, (1, 1))
        self.migrate(write=True)
        self.assertEqual(self.backup.read_bytes(), FIXTURE)

    def test_session_guard_missing_and_invalid_bus_fail_closed(self):
        from unittest.mock import patch
        self.guard.stop()
        with patch.dict(self.m.os.environ, {}, clear=True):
            with self.assertRaisesRegex(self.m.MigrationError, 'DBUS_SESSION_BUS_ADDRESS'):
                self.m.assert_offline()
        with patch.dict(self.m.os.environ, {'DBUS_SESSION_BUS_ADDRESS': 'unix:path=/nonexistent/sector-test-bus'}):
            with self.assertRaises(self.m.MigrationError):
                self.m.assert_offline()

    def test_session_guard_rejects_autolaunch_fallback(self):
        from unittest.mock import patch
        self.guard.stop()
        address = 'unix:path=/nonexistent;autolaunch:'
        with patch.dict(self.m.os.environ, {'DBUS_SESSION_BUS_ADDRESS': address}), \
                patch.object(self.m, '_dbus_library', side_effect=AssertionError('must not connect')):
            with self.assertRaises(self.m.MigrationError):
                self.m.assert_offline()

    def test_session_guard_private_bus_without_shell(self):
        import subprocess
        from unittest.mock import patch
        self.guard.stop()
        daemon = subprocess.Popen(['dbus-daemon', '--session', '--nofork', '--print-address=1'],
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        try:
            address = daemon.stdout.readline().strip()
            self.assertTrue(address)
            with patch.dict(self.m.os.environ, {'DBUS_SESSION_BUS_ADDRESS': address}):
                self.m.assert_offline()
                self.migrate(write=True)
                self.m.rollback(self.config, manifest=self.manifest, write=True, offline=True)
                self.assertEqual(self.config.read_bytes(), FIXTURE)
                # A harmless test client owns the name; no plasmashell is started.
                import ctypes as c
                lib = self.m._dbus_library()
                conn = lib.dbus_connection_open_private(address.encode(), None)
                self.assertTrue(conn)
                try:
                    self.assertTrue(lib.dbus_bus_register(conn, None))
                    request = lib.dbus_bus_request_name
                    request.argtypes = [c.c_void_p, c.c_char_p, c.c_uint, c.c_void_p]
                    request.restype = c.c_int
                    self.assertEqual(request(conn, b'org.kde.plasmashell', 4, None), 1)
                    with self.assertRaisesRegex(self.m.MigrationError, 'plasmashell is running'):
                        self.m.assert_offline()
                finally:
                    lib.dbus_connection_close(conn)
                    lib.dbus_connection_unref(conn)
        finally:
            daemon.terminate()
            daemon.communicate(timeout=5)

    def test_reverse_transform_preserves_new_runtime_settings(self):
        self.assertTrue(hasattr(self.m, 'transform'), 'parent transform API missing')
        target = self.m.transform(FIXTURE, ['1']) + b'\n# new settings\n'
        self.assertEqual(self.m.transform(target, ['1'], source=SECTOR, target=STOCK),
                         FIXTURE + b'\n# new settings\n')

    def test_directory_lock_refuses_concurrent_migration(self):
        with self.m._lock(self.config):
            with self.assertRaisesRegex(self.m.MigrationError, 'Concurrent migration'):
                self.migrate(write=True)
        self.assertEqual(self.config.read_bytes(), FIXTURE)

    def test_cli_dry_run_and_required_paths(self):
        import subprocess
        import sys
        args = [sys.executable, str(MODULE), 'migrate', '--config', str(self.config),
                '--containment-id', '1', '--source-plugin', STOCK, '--target-plugin', SECTOR,
                '--plasma-version', '6.8.2', '--backup', str(self.backup), '--manifest', str(self.manifest)]
        result = subprocess.run(args, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('"written": false', result.stdout)
        self.assertEqual(self.config.read_bytes(), FIXTURE)
        self.assertFalse(self.backup.exists())
        self.assertNotEqual(subprocess.run([sys.executable, str(MODULE), 'migrate'], capture_output=True).returncode, 0)


if __name__ == '__main__':
    unittest.main()
