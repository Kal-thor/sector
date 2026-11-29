#!/usr/bin/env python3
"""Packaging invariants: our names, upstream attribution, no stock overwrite."""
import hashlib
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class PackageTests(unittest.TestCase):
    def test_separate_identity_and_preserved_vendor(self):
        generator = ROOT / 'packaging/prepare_package.py'
        self.assertTrue(generator.exists(), 'Sector package generator is missing')
        spec = importlib.util.spec_from_file_location('prepare', generator)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        vendor = ROOT / 'vendor/plasma-desktop/containments/desktop/package'
        before = {str(p.relative_to(vendor)): hashlib.sha256(p.read_bytes()).hexdigest()
                  for p in vendor.rglob('*') if p.is_file()}
        stage = ROOT / 'stage'
        stage.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=stage) as temporary:
            package = mod.prepare(Path(temporary))
            meta = json.loads((package / 'metadata.json').read_text())
            self.assertEqual(meta['KPlugin']['Id'], 'local.sector.desktop')
            self.assertEqual(meta['KPlugin']['Name'], 'Sector Desktop (Development)')
            self.assertEqual(meta['X-Plasma-ContainmentType'], 'Desktop')
            self.assertNotIn('X-Plasma-RootPath', meta)
            self.assertTrue(meta['KPlugin']['Authors'])
            self.assertEqual(meta['KPlugin']['License'], 'GPL-2.0+')
            self.assertNotIn('BugReportUrl', meta['KPlugin'])
            qml = '\n'.join(p.read_text() for p in package.rglob('*.qml'))
            self.assertNotIn('import org.kde.private.desktopcontainment.folder', qml)
            self.assertIn('import local.sector.folder as Folder', qml)
            view=(package / 'contents/ui/FolderView.qml').read_text()
            self.assertIn('Folder.AssignmentBridge {', view)
            self.assertIn('enabled: root.isContainment && main.isRootView', view)
            self.assertIn('excludedUrls: sectorAssignments.urls', view)
            # Right-drag fence sketch: Sector-owned component plus one guarded call per hook.
            self.assertTrue((package / 'contents/ui/SectorSketch.qml').is_file())
            for hook in ('SectorSketch {', 'bridge: sectorAssignments', 'if (sectorSketch.begin(mouse))',
                         'if (sectorSketch.update(mouse)) return;', 'if (sectorSketch.finish(mouse))',
                         'sectorSketch.cancel(); pressCanceled();'):
                self.assertEqual(view.count(hook), 1, hook)
            self.assertLess(view.index('if (sectorSketch.begin(mouse))'),
                            view.index("// If it's the desktop, fall through to the desktop context menu plugin"))
            self.assertNotIn('Plasmoid.pluginName === "org.kde.plasma.folder"', qml)
            self.assertIn('Plasmoid.pluginName === "local.sector.desktop"', qml)
            self.assertFalse((Path(temporary) / 'share/plasma/plasmoids/org.kde.plasma.folder').exists())
            self.assertTrue((package / 'UPSTREAM.json').exists())
        after = {str(p.relative_to(vendor)): hashlib.sha256(p.read_bytes()).hexdigest()
                 for p in vendor.rglob('*') if p.is_file()}
        self.assertEqual(before, after)

    def test_refuses_to_stage_outside_project(self):
        generator = ROOT / 'packaging/prepare_package.py'
        self.assertTrue(generator.exists(), 'Sector package generator is missing')
        spec = importlib.util.spec_from_file_location('prepare', generator)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        with self.assertRaises(ValueError):
            mod.prepare(Path.home() / '.local')


if __name__ == '__main__':
    unittest.main()
