#!/usr/bin/env python3
"""Stage a separately identified Folder View package; never install into KDE.

Upstream package QML is kept unmodified in vendor/. Only the namespace and
identity substitutions below are applied to the generated development package.
"""
import argparse
import json
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / 'vendor/plasma-desktop'
OVERLAY = ROOT / 'package'
PLUGIN_ID = 'local.sector.desktop'
UPSTREAM = {
    'repository': 'https://invent.kde.org/plasma/plasma-desktop.git',
    'tag': 'v6.8.2',
    'commit': '3a67a04b656bda45b2c175b5f12bb7e4222d5026',
    'status': 'Modified Sector development derivative; not an official KDE package',
    'package_substitutions': {
        'org.kde.private.desktopcontainment.folder': 'local.sector.folder',
        'Plasmoid.pluginName === "org.kde.plasma.folder"': 'Plasmoid.pluginName === "local.sector.desktop"',
    },
}


# Right-drag on blank desktop sketches a fence (SectorSketch.qml). Each hook is
# a guarded one-line call into Sector-owned code, so the upstream logic stays
# as it is and a changed upstream anchor fails loudly instead of silently.
SKETCH_HOOKS = [
    ('        property bool renameByLabelClickInitiated: false\n',
     '''        property bool renameByLabelClickInitiated: false

        SectorSketch {
            id: sectorSketch
            bridge: sectorAssignments
            replayMenu: (x, y, modifiers) => eventGenerator.sendMouseEvent(root, Folder.EventGenerator.MouseButtonPress,
                x, y, Qt.RightButton, Qt.RightButton, modifiers)
        }
'''),
    ("                    // If it's the desktop, fall through to the desktop context menu plugin\n",
     '''                    if (sectorSketch.begin(mouse)) {
                        mouse.accepted = true;
                        main.pressed();
                        return;
                    }

                    // If it's the desktop, fall through to the desktop context menu plugin
'''),
    ('        onPositionChanged: mouse => {\n',
     '        onPositionChanged: mouse => {\n            if (sectorSketch.update(mouse)) return;\n'),
    ('        onReleased: mouse => {\n',
     '        onReleased: mouse => {\n            if (sectorSketch.finish(mouse)) { clearPressState(); return; }\n'),
    ('        onCanceled: pressCanceled()\n',
     '        onCanceled: { sectorSketch.cancel(); pressCanceled(); }\n'),
]


def inject_sketch(text):
    for anchor, replacement in SKETCH_HOOKS:
        if text.count(anchor) != 1:
            raise ValueError(f'Upstream FolderView sketch anchor changed: {anchor.strip()[:60]}')
        text = text.replace(anchor, replacement)
    return text


def prepare(stage):
    stage = Path(stage).resolve()
    if not stage.is_relative_to(ROOT / 'stage'):
        raise ValueError('Only project-local native-desktop/stage destinations are allowed')
    target = stage / 'share/plasma/plasmoids' / PLUGIN_ID
    if target.exists():
        if not (target / 'UPSTREAM.json').is_file():
            raise ValueError('Refusing to overwrite an unmarked package')
        shutil.rmtree(target)
    shutil.copytree(VENDOR / 'containments/desktop/package', target)
    for path in target.rglob('*.qml'):
        text = path.read_text()
        for old, new in UPSTREAM['package_substitutions'].items():
            text = text.replace(old, new)
        if path.name == 'FolderView.qml':
            anchor='        Folder.FolderModel {\n            id: dir'
            if text.count(anchor)!=1:
                raise ValueError('Upstream FolderView model anchor changed')
            text=text.replace(anchor, '''        Folder.AssignmentBridge {
            id: sectorAssignments
            enabled: root.isContainment && main.isRootView
        }

        Folder.FolderModel {
            id: dir
            excludedUrls: sectorAssignments.urls''')
            text = inject_sketch(text)
        path.write_text(text)
    # Sector-owned package QML (not derived from upstream files).
    shutil.copytree(OVERLAY, target, dirs_exist_ok=True)
    meta = json.loads((VENDOR / 'containments/folder/metadata.json').read_text())
    # Do not advertise upstream branding or send derivative bugs to KDE.
    for key in list(meta['KPlugin']):
        if key.startswith(('Name[', 'Description[')) or key in ('BugReportUrl', 'Website'):
            del meta['KPlugin'][key]
    meta['KPlugin'].update(Id=PLUGIN_ID, Name='Sector Desktop (Development)',
                           Description='Development Folder View derivative for Sector; not ready for daily use')
    meta.pop('X-Plasma-RootPath', None)
    (target / 'metadata.json').write_text(json.dumps(meta, indent=2, ensure_ascii=False) + '\n')
    (target / 'UPSTREAM.json').write_text(json.dumps(UPSTREAM, indent=2) + '\n')
    shutil.copytree(VENDOR / 'LICENSES', target / 'LICENSES')
    return target


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stage', type=Path, default=ROOT / 'stage')
    print(prepare(parser.parse_args().stage))
