#!/usr/bin/env python3
"""Spike 005: can STOCK Folder View hide fenced icons through KDE's `.hidden`
list, and can Dolphin still show them? Invoked ONLY by host_check.py
--hidden-list inside the disposable KWin/Plasma host. Observes and records;
it does not change production code or the user's session.
"""
import json
import os
from pathlib import Path
import subprocess
import time

from everyday_session import EverydaySession

HIDE = ['Sector Notes.txt', 'literal[1]*?.txt', 'Link.desktop']


class HiddenListSession(EverydaySession):
    def __init__(self):
        super().__init__()
        self.findings = {}

    def note(self, key, value):
        self.findings[key] = value
        print('SECTOR_HIDDEN ' + json.dumps({key: value}), flush=True)

    def names(self):
        return sorted(self.record().get('names', []))

    def write_hidden(self, names):
        # Same way a helper would: write a temporary file, then rename it in.
        target = self.desktop / '.hidden'
        temporary = self.desktop / '.hidden.sector-tmp'
        temporary.write_text(''.join(n + '\n' for n in names))
        os.replace(temporary, target)

    def timed(self, expected, label, timeout=15):
        start = time.monotonic()
        try:
            self.wait(lambda: self.names() == sorted(expected), label, timeout=timeout)
            value = round(time.monotonic() - start, 2)
        except AssertionError:
            value = None
        self.note(label + '-seconds', value)
        return value

    def screenshot(self, name):
        path = self.evidence / (name + '.png')
        subprocess.run(['spectacle', '-b', '-n', '-f', '-o', str(path)], timeout=20,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return path.exists()

    # --- Desktop (stock Folder View) -------------------------------------
    def desktop_checks(self):
        self.script('''var d=desktops()[0];d.currentConfigGroup=["General"];
            d.writeConfig("url","desktop:/");d.reloadConfig();''')
        self.wait(lambda: self.names() == self.all_names, 'stock desktop:/ listing')
        self.note('plugin', self.record().get('plugin'))
        baseline = self.configure_manual()
        remaining = {k: v for k, v in baseline.items() if k not in HIDE}

        self.write_hidden(HIDE)
        if self.timed(list(remaining), 'hide-live') is None:
            # Not picked up on its own: does a directory change nudge it?
            (self.desktop / '.sector-nudge').write_text('x')
            (self.desktop / '.sector-nudge').unlink()
            self.timed(list(remaining), 'hide-after-nudge')
        self.note('hidden-exact', self.names())
        time.sleep(1)
        self.note('loose-positions-kept', self.record().get('icons') == remaining)
        self.screenshot('hidden-01-desktop-hidden')

        self.stop_shell()
        self.start_shell()
        self.wait(lambda: self.record().get('icons'), 'cold shell icons')
        time.sleep(1.5)
        self.note('cold-restart-still-hidden', self.names() == sorted(remaining))
        self.note('cold-restart-positions-kept', self.record().get('icons') == remaining)

        self.write_hidden([])
        if self.timed(self.all_names, 'unhide-live') is None:
            (self.desktop / '.sector-nudge').write_text('x')
            (self.desktop / '.sector-nudge').unlink()
            self.timed(self.all_names, 'unhide-after-nudge')
        time.sleep(1.5)
        icons = self.record().get('icons', {})
        self.note('unhidden-positions-restored', {n: icons.get(n) == baseline[n] for n in HIDE})
        self.note('unhidden-positions', {n: [icons.get(n), baseline[n]] for n in HIDE})
        self.screenshot('hidden-02-desktop-restored')
        # Leave the fenced set hidden for the Dolphin part.
        self.write_hidden(HIDE)
        self.wait(lambda: self.names() == sorted(remaining), 'rehide for Dolphin')

    # --- Dolphin ----------------------------------------------------------
    def dolphin_names(self, process):
        desktop = self.atspi.get_desktop(0)
        names = set()
        def walk(node, depth=0):
            if node is None or depth > 30 or len(names) > 2000:
                return
            name = node.get_name()
            if name:
                names.add(name)
            for i in range(node.get_child_count()):
                walk(node.get_child_at_index(i), depth + 1)
        for i in range(desktop.get_child_count()):
            app = desktop.get_child_at_index(i)
            if app.get_process_id() == process.pid:
                walk(app)
        return names

    def open_dolphin(self, folder, label):
        process = subprocess.Popen(['dolphin', '--new-window', str(folder)],
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.wait(lambda: 'visible-marker.txt' in self.dolphin_names(process)
                  or 'Readme.txt' in self.dolphin_names(process), 'Dolphin listing: ' + label, timeout=40)
        time.sleep(1.5)
        return process

    def close_dolphin(self, process):
        process.terminate()
        process.wait(timeout=10)

    def dolphin_checks(self):
        socket = Path(os.environ['XDG_RUNTIME_DIR']) / 'hidden-a11y'
        address = 'unix:path=' + str(socket)
        os.environ['AT_SPI_BUS_ADDRESS'] = address
        self.a11y_bus = subprocess.Popen(['dbus-daemon', '--nofork',
            '--config-file=/usr/share/defaults/at-spi2/accessibility.conf', '--address=' + address])
        self.wait(lambda: socket.exists(), 'private accessibility bus')
        os.environ['QT_LINUX_ACCESSIBILITY_ALWAYS_ON'] = '1'
        import gi
        gi.require_version('Atspi', '2.0')
        from gi.repository import Atspi
        self.atspi = Atspi
        os.chdir(self.home)
        (self.desktop / 'visible-marker.txt').write_text('loose\n')
        other = self.home / 'Documents'
        other.mkdir(exist_ok=True)
        (other / 'Readme.txt').write_text('ordinary\n')
        (other / '.dotfile-should-stay-hidden').write_text('hidden\n')
        config = Path(os.environ['XDG_CONFIG_HOME']) / 'dolphinrc'
        # "Remember display style for each folder" (Dolphin: Configure > View).
        config.write_text('[General]\nGlobalViewProps=false\nShowFullPath=true\n')

        d = self.open_dolphin(self.desktop, 'desktop default')
        names = self.dolphin_names(d)
        self.note('dolphin-default-fenced-visible', {n: n in names for n in HIDE})
        self.screenshot('hidden-03-dolphin-default')
        self.input('show-hidden')
        time.sleep(2)
        names = self.dolphin_names(d)
        self.note('dolphin-show-hidden-fenced-visible', {n: n in names for n in HIDE})
        self.note('dolphin-show-hidden-lists-.hidden-file', '.hidden' in names)
        self.screenshot('hidden-04-dolphin-show-hidden')
        self.close_dolphin(d)

        d = self.open_dolphin(other, 'other folder')
        names = self.dolphin_names(d)
        self.note('dolphin-other-folder-dotfile-visible', '.dotfile-should-stay-hidden' in names)
        self.screenshot('hidden-05-dolphin-other-folder')
        self.close_dolphin(d)

        d = self.open_dolphin(self.desktop, 'desktop reopened')
        names = self.dolphin_names(d)
        self.note('dolphin-reopen-remembers-desktop', {n: n in names for n in HIDE})
        self.close_dolphin(d)
        # What tools/sector.sh install does: write the setting up front (no
        # Ctrl+H); a fresh Dolphin must show the fenced files on ~/Desktop only.
        preset = ('[Dolphin]\nTimestamp=2026,11,25,12,0,0.000\nVersion=4\n\n'
                  '[Settings]\nHiddenFilesShown=true\n').encode()
        os.removexattr(self.desktop, 'user.kde.fm.viewproperties#1')
        os.setxattr(self.desktop, 'user.kde.fm.viewproperties#1', preset)
        d = self.open_dolphin(self.desktop, 'desktop preset by installer')
        names = self.dolphin_names(d)
        self.note('dolphin-installer-preset-fenced-visible', {n: n in names for n in HIDE})
        self.screenshot('hidden-06-dolphin-installer-preset')
        self.close_dolphin(d)
        d = self.open_dolphin(other, 'other folder after preset')
        self.note('dolphin-installer-preset-other-dotfile-visible', '.dotfile-should-stay-hidden' in self.dolphin_names(d))
        self.close_dolphin(d)
        stored = {}
        try:
            stored['xattrs'] = {k: os.getxattr(self.desktop, k).decode(errors='replace')[:400]
                                for k in os.listxattr(self.desktop)}
        except OSError as error:
            stored['xattrs'] = 'unavailable: ' + str(error)
        directory = self.desktop / '.directory'
        stored['.directory'] = directory.read_text()[:400] if directory.exists() else None
        view_props = Path(os.environ['XDG_DATA_HOME']) / 'dolphin/view_properties'
        stored['view_properties'] = sorted(str(p.relative_to(view_props)) for p in view_props.rglob('*')) \
            if view_props.exists() else None
        self.note('dolphin-storage', stored)

    def run(self):
        self.compile_input()
        self.start_shell()
        self.desktop_checks()
        self.dolphin_checks()


def main():
    host = HiddenListSession()
    try:
        host.run()
        print('SECTOR_RESULT ' + json.dumps({'success': True, 'findings': host.findings}), flush=True)
    except Exception as error:
        print('SECTOR_RESULT ' + json.dumps({'success': False, 'findings': host.findings,
                                             'error': str(error)}), flush=True)
        raise
    finally:
        for name in ('.hidden', 'visible-marker.txt'):
            try:
                (host.desktop / name).unlink()
            except FileNotFoundError:
                pass
        host.close()
        if getattr(host, 'a11y_bus', None):
            host.a11y_bus.terminate()


if __name__ == '__main__':
    main()
