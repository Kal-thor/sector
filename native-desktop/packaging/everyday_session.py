#!/usr/bin/env python3
"""Everyday-use checks; invoked ONLY by host_check.py --everyday.

Uses HostSession's private bus and real Wayland drag transport. Failed checks are
retained, never retried as if they had passed. Missing-reference policy is observed,
not prescribed. No production files or real-session services are modified.
"""
import hashlib
import json
import os
from pathlib import Path
import shlex
import stat
import subprocess
import sys
import time
from urllib.parse import unquote

from position_session import HostSession, ROOT


class EverydaySession(HostSession):
    def __init__(self):
        # Check before HostSession connects to any session bus.
        home = Path(os.environ['HOME'])
        assert home == home.resolve() and home.parent.parent == ROOT / 'stage'
        assert home.parent.name.startswith('host-bridge-') and home.name == 'home'
        assert os.environ.get('WAYLAND_DISPLAY') == 'sector-test'
        runtime = Path(os.environ['XDG_RUNTIME_DIR'])
        socket = runtime / 'sector-test'
        assert stat.S_ISSOCK(socket.lstat().st_mode) and socket.stat().st_uid == os.getuid()
        assert os.environ.get('DBUS_SESSION_BUS_ADDRESS'), 'No private session bus'
        assert not os.environ.get('DISPLAY'), 'Inherited X11 display'
        for key in ('XDG_CONFIG_HOME', 'XDG_DATA_HOME', 'XDG_CACHE_HOME', 'XDG_STATE_HOME'):
            assert Path(os.environ[key]).resolve().is_relative_to(home.parent)
        assert Path(os.environ['SECTOR_HOST_LOG']).resolve().is_relative_to(home.parent / 'evidence')
        # Verify the D-Bus owner of KWin is a process launched into this HOME.
        from gi.repository import Gio, GLib
        bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
        pid = bus.call_sync('org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus',
            'GetConnectionUnixProcessID', GLib.Variant('(s)', ('org.kde.KWin',)), None,
            Gio.DBusCallFlags.NO_AUTO_START, 3000, None).unpack()[0]
        # KWin disables dumpability: /proc/PID/environ may be unreadable even
        # for its same-UID child. The runner execs this driver as KWin's session
        # child; require that exact private-bus owner to be our direct parent.
        assert pid == os.getppid(), 'Private-bus KWin is not this session parent'
        command = Path(f'/proc/{pid}/cmdline').read_bytes().split(b'\0')
        assert b'--virtual' in command and b'--socket' in command
        assert command[command.index(b'--socket') + 1] == b'sector-test'
        super().__init__()
        self.results = []
        self.evidence = self.log.parent
        self.input_tool = self.home / 'everyday-input'
        self.marker = self.home / 'everyday-launch-marker'
        self.fence = None

    def emit(self, name, status, **details):
        entry = dict(check=name, status=status, **details)
        self.results.append(entry)
        print('SECTOR_EVERYDAY ' + json.dumps(entry), flush=True)
        (self.evidence / '28-everyday-checks.json').write_text(json.dumps(self.results, indent=2) + '\n')

    def check(self, name, function):
        try:
            details = function()
            self.emit(name, 'pass', evidence=details)
            return True
        except Exception as error:
            image = self.evidence / ('failure-' + name.replace(' ', '_').replace('/', '_') + '.png')
            subprocess.run(['spectacle', '-b', '-n', '-f', '-o', str(image)],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=12)
            self.emit(name, 'fail', error=f'{type(error).__name__}: {error}',
                      native=self.record(), state=self.safe_state())
            return False

    def safe_state(self):
        try:
            return json.loads(self.call('State')) if self.helper else None
        except Exception as error:
            return {'unavailable': str(error)}

    def guard_input(self):
        assert Path.home() == self.home and os.environ['WAYLAND_DISPLAY'] == 'sector-test'
        assert self.shell and self.shell.poll() is None, 'Private shell is not alive'
        assert self.home.parent.name.startswith('host-bridge-')

    def input(self, action, point=None):
        self.guard_input()
        env = dict(os.environ, SECTOR_EVERYDAY_HOME=str(self.home))
        args = [str(self.input_tool), action]
        if point:
            args += [str(point['x']), str(point['y'])]
        subprocess.run(args, check=True, env=env, timeout=8)

    def compile_input(self):
        protocol = ROOT / 'tests/fake-input.xml'
        subprocess.run(['wayland-scanner', 'client-header', str(protocol), str(self.home / 'fake-input-client.h')], check=True)
        subprocess.run(['wayland-scanner', 'private-code', str(protocol), str(self.home / 'fake-input-client.c')], check=True)
        flags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', '--libs', 'wayland-client'], text=True))
        subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', str(ROOT / 'tests/everyday-input.c'),
                        str(self.home / 'fake-input-client.c'), '-I', str(self.home), *flags,
                        '-o', str(self.input_tool)], check=True)

    @staticmethod
    def fingerprint(path):
        st = path.lstat()
        value = dict(inode=st.st_ino, mode=st.st_mode, size=st.st_size, mtime_ns=st.st_mtime_ns)
        if path.is_symlink():
            value['link'] = os.readlink(path)
            value['target'] = str(path.resolve())
            value['target_fingerprint'] = EverydaySession.fingerprint(path.resolve())
        elif path.is_file():
            value['sha256'] = hashlib.sha256(path.read_bytes()).hexdigest()
        elif path.is_dir():
            value['children'] = {p.name: EverydaySession.fingerprint(p) for p in sorted(path.iterdir())}
        return value

    def fixtures(self):
        folder = self.desktop / 'Everyday Folder'
        folder.mkdir()
        (folder / 'nested.txt').write_text('Harmless folder payload; do not modify.\n')
        # Use the XDG location shared by the driver AND already-running private
        # bus/portal. Mutating only this child's XDG_DATA_DIRS leaves the portal
        # unable to resolve our MIME handler and launches the system default.
        applications = Path(os.environ['XDG_DATA_HOME']) / 'applications'
        applications.mkdir(parents=True, exist_ok=True)
        command = self.home / 'everyday-marker.sh'
        command.write_text('#!/bin/sh\n' + 'test "$HOME" = ' + shlex.quote(str(self.home)) + ' || exit 73\n'
                           + 'printf "launched\\n" >> ' + shlex.quote(str(self.marker)) + '\n')
        command.chmod(0o700)
        target = applications / 'everyday-marker.desktop'
        target.write_text('[Desktop Entry]\nType=Application\nName=Everyday Link.desktop\n'
                          'Icon=application-x-executable\nTerminal=false\nStartupNotify=false\n'
                          'Exec=/bin/sh "' + str(command) + '"\n')
        target.chmod(0o700)
        link = self.desktop / 'Everyday Link.desktop'
        link.symlink_to(target)
        # Verify normal file/folder dispatch without launching a real editor or
        # file manager. These associations exist only inside this private HOME.
        self.open_marker = self.home / 'everyday-open-marker'
        opener = self.home / 'everyday-open.sh'
        opener.write_text('#!/bin/sh\n' + 'test "$HOME" = ' + shlex.quote(str(self.home)) + ' || exit 73\n'
                          + 'printf "%s\\n" "$1" >> ' + shlex.quote(str(self.open_marker)) + '\n')
        opener.chmod(0o700)
        handler = applications / 'everyday-opener.desktop'
        handler.write_text('[Desktop Entry]\nType=Application\nName=Sector Private Opener\n'
                           'MimeType=inode/directory;text/plain;\nTerminal=false\nStartupNotify=false\n'
                           'Exec=/bin/sh "' + str(opener) + '" %u\n')
        (Path(os.environ['XDG_CONFIG_HOME']) / 'mimeapps.list').write_text(
            '[Default Applications]\ninode/directory=everyday-opener.desktop;\ntext/plain=everyday-opener.desktop;\n')
        # Separate fixtures for intentional destructive operations.
        for name in ('Everyday Keyboard.txt', 'Everyday Outside Rename.txt', 'Everyday Outside Delete.txt'):
            (self.desktop / name).write_text('Disposable independent fixture: ' + name + '\n')
        self.preserved = [p for p in self.desktop.iterdir() if p.name not in
                          ('Everyday Keyboard.txt', 'Everyday Outside Rename.txt', 'Everyday Outside Delete.txt')]
        self.preserved += [target, command, opener, handler]
        self.before = {str(p): self.fingerprint(p) for p in self.preserved}
        self.all_names = sorted(p.name for p in self.desktop.iterdir())
        (self.evidence / '28-everyday-fingerprints-before.json').write_text(json.dumps(self.before, indent=2) + '\n')
        return {'folder': str(folder), 'launcherSymlink': str(link), 'launcherTarget': str(target),
                'execScript': command.read_text(), 'fingerprints': self.before}

    def items(self):
        return next(f['items'] for f in json.loads(self.call('State'))['fences'] if f['id'] == self.fence)

    def tile(self):
        geometry = next(f['geometry'] for f in json.loads(self.call('State'))['fences'] if f['id'] == self.fence)
        return {'x': geometry['x'] + 50, 'y': geometry['y'] + 68}

    def loose(self, name):
        self.wait(lambda: self.record().get('icons', {}).get(name), 'native icon: ' + name, timeout=8)
        # A returned row can precede the grid's next layout polish. Re-read the
        # coordinates after that frame instead of clicking the previous cell.
        time.sleep(.35)
        return self.wait(lambda: self.record().get('icons', {}).get(name), 'settled native icon: ' + name, timeout=8)

    def same_fixtures(self):
        after = {str(p): self.fingerprint(p) for p in self.preserved}
        (self.evidence / '28-everyday-fingerprints-after.json').write_text(json.dumps(after, indent=2) + '\n')
        assert after == self.before, 'Preserved fixture content/identity changed'
        return {'unchanged': True, 'count': len(after)}

    def transfer(self, name):
        assert not self.items(), 'Transfer requires an empty fence'
        url = (self.desktop / name).as_uri()
        initial = self.fingerprint(self.desktop / name)
        self.guard_input()
        source = self.loose(name)
        self.drag(source, self.tile())
        self.wait(lambda: list(map(unquote, self.items())) == [unquote(url)], 'pointer claim lexical URL', timeout=8)
        self.wait(lambda: name not in self.record()['names'], 'claimed icon hidden', timeout=8)
        assert self.fingerprint(self.desktop / name) == initial
        claimed = dict(native=self.record(), items=self.items())
        self.drag(self.tile(), {'x': 900, 'y': 650})
        self.wait(lambda: not self.items(), 'pointer release removed reference', timeout=8)
        self.loose(name)
        assert self.fingerprint(self.desktop / name) == initial
        return {'source': source, 'claimed': claimed, 'released': self.record(), 'fingerprint': initial}

    def cleanup_claims(self):
        for url in list(self.items()):
            assert self.call('RemoveItem', '(ss)', (self.fence, url))
        self.wait(lambda: not self.items(), 'cleanup independent test claims', timeout=4)

    def launch(self, fenced):
        name = 'Everyday Link.desktop'
        url = (self.desktop / name).as_uri()
        assert not self.items(), 'Launch requires an empty fence'
        if fenced:
            assert self.call('AddUrls', '(sas)', (self.fence, [url])) == 1
            self.wait(lambda: name not in self.record()['names'], 'launcher claim hidden', timeout=6)
            point = self.tile()
        else:
            point = self.loose(name)
        count = self.marker.read_text().count('launched\n') if self.marker.exists() else 0
        self.input('double', point)
        self.wait(lambda: self.marker.exists() and self.marker.read_text().count('launched\n') > count,
                  'harmless launcher marker after native double-click', timeout=10)
        time.sleep(.6)
        new_count = self.marker.read_text().count('launched\n')
        assert new_count == count + 1, f'Double-click launched {new_count-count} times'
        return {'point': point, 'marker': str(self.marker), 'before': count, 'after': new_count,
                'surface': 'fence' if fenced else 'loose desktop'}

    def keyboard_selection(self):
        point = self.loose('Everyday Keyboard.txt')
        self.input('click', point)
        self.wait(lambda: self.record().get('selection') == 1, 'pointer selected native fixture', timeout=5)
        before = self.record()
        assert 'currentIndex' in before, 'Missing parent currentIndex probe'
        self.input('right-key')
        self.wait(lambda: self.record().get('currentIndex') != before['currentIndex']
                  and self.record().get('selection') == 1, 'keyboard moved native selection', timeout=5)
        return {'before': before, 'after': self.record()}

    def fence_keyboard(self):
        first = self.desktop / 'Fence Keyboard A.txt'
        second = self.desktop / 'Fence Keyboard B.txt'
        for path in (first, second):
            path.write_text('Private fence keyboard fixture\n')
            self.loose(path.name)
        before = self.fingerprint(second)
        assert self.call('AddUrls', '(sas)', (self.fence, [first.as_uri(), second.as_uri()])) == 2
        self.wait(lambda: all(p.name not in self.record()['names'] for p in (first, second)), 'keyboard fixtures claimed')
        time.sleep(.35)
        self.input('click', self.tile())
        self.input('right-key')
        count = len(self.open_marker.read_text().splitlines()) if self.open_marker.exists() else 0
        self.input('enter')
        self.wait(lambda: self.open_marker.exists() and len(self.open_marker.read_text().splitlines()) == count + 1,
                  'fence ArrowRight Enter opens second item')
        assert unquote(self.open_marker.read_text().splitlines()[-1]) in (str(second), unquote(second.as_uri()))
        self.input('rename')
        renamed = self.desktop / 'everyday-renamed.txt'
        self.wait(lambda: renamed.exists() and not second.exists(), 'fence F2 renames file')
        assert self.fingerprint(renamed) == before
        self.wait(lambda: unquote(renamed.as_uri()) in list(map(unquote, self.items())), 'renamed item retains ownership')
        self.wait(lambda: renamed.name not in self.record()['names'], 'renamed item stays suppressed')
        self.stop_helper()
        self.fence = self.start_helper()
        self.wait(lambda: unquote(renamed.as_uri()) in list(map(unquote, self.items())), 'renamed reference persists')
        assert self.call('RenameItem', '(sss)', (self.fence, renamed.as_uri(), second.name))
        assert second.exists() and not renamed.exists()
        self.cleanup_claims()
        return {'navigation': 'ArrowRight then Enter opened second item', 'rename': 'F2 dialog renamed original and retained claim',
                'fingerprint': before, 'coldHelperRestore': True}

    def helper_does_not_steal_focus(self):
        self.input('click', self.loose('Everyday Keyboard.txt'))
        self.wait(lambda: self.record().get('selection') == 1, 'desktop focused before helper restart')
        self.stop_helper()
        before = self.record()['currentIndex']
        self.fence = self.start_helper()
        self.input('move', self.tile())
        self.input('right-key')
        self.wait(lambda: self.record().get('currentIndex') != before, 'helper startup/hover did not steal keyboard focus')
        return {'desktopBefore': before, 'desktopAfter': self.record()['currentIndex']}

    def open_target(self, name, fenced):
        assert not self.items(), 'Open requires an empty fence'
        path = self.desktop / name
        if fenced:
            assert self.call('AddUrls', '(sas)', (self.fence, [path.as_uri()])) == 1
            self.wait(lambda: name not in self.record()['names'], 'open target claimed', timeout=6)
            point = self.tile()
        else:
            point = self.loose(name)
        before = self.open_marker.read_text().splitlines() if self.open_marker.exists() else []
        self.input('double', point)

        self.wait(lambda: self.open_marker.exists() and len(self.open_marker.read_text().splitlines()) > len(before),
                  'private MIME handler receives target', timeout=10)
        time.sleep(.6)
        after = self.open_marker.read_text().splitlines()
        assert len(after) == len(before) + 1, after
        assert unquote(after[-1]) in (str(path), unquote(path.as_uri())), after
        return {'target': str(path), 'received': after[-1], 'surface': 'fence' if fenced else 'desktop',

                'scope': 'Dispatch to a harmless private MIME handler, not actual editor/file-manager UX'}

    def keyboard_rename(self):
        original = self.desktop / 'Everyday Keyboard.txt'
        target = self.desktop / 'everyday-renamed.txt'
        before = self.fingerprint(original)
        assert not target.exists()
        self.input('click', self.loose(original.name))
        self.wait(lambda: self.record().get('selection') == 1, 'rename fixture selected', timeout=5)
        self.input('rename')
        self.wait(lambda: target.exists() and not original.exists(), 'F2 native rename committed', timeout=8)
        assert self.fingerprint(target) == before, 'Rename changed file identity/content'
        self.loose(target.name)
        return {'old': str(original), 'new': str(target), 'preserved': before, 'native': self.record()}

    def native_menu(self):
        point = self.loose('Everyday Keyboard.txt' if (self.desktop / 'Everyday Keyboard.txt').exists()
                           else 'everyday-renamed.txt')
        self.input('right', point)
        time.sleep(.6)
        image = self.evidence / '28-everyday-native-menu.png'
        # Spectacle uses ONLY the guarded private session bus and compositor.
        try:
            result = subprocess.run(['spectacle', '-b', '-n', '-f', '-o', str(image)],
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=12)
            assert result.returncode == 0 and image.exists() and image.stat().st_size > 0, result.stdout
            self.emit('native-right-click-menu', 'untested', reason='Real right-click sent; menu contents require visual inspection of capture',
                      screenshot=str(image), native=self.record())
        except Exception as error:
            self.emit('native-right-click-menu', 'untested', reason=f'Real right-click sent; capture unavailable: {error}')
        finally:
            self.input('escape')

    def outside_change(self, deletion):
        name = 'Everyday Outside Delete.txt' if deletion else 'Everyday Outside Rename.txt'
        original = self.desktop / name
        url = original.as_uri()
        before = self.fingerprint(original)
        assert self.call('AddUrls', '(sas)', (self.fence, [url])) == 1
        self.wait(lambda: name not in self.record()['names'], 'outside-change fixture claimed', timeout=6)
        if deletion:
            original.unlink()
            target = None
        else:
            target = self.desktop / 'Everyday Outside Renamed.txt'
            original.rename(target)
            self.loose(target.name)
            assert self.fingerprint(target) == before
        time.sleep(2)
        assert not original.exists()
        assert name not in self.record()['names']
        state = self.safe_state()
        items = self.items()
        repaired = None
        if deletion:
            # Let the normal refresh timer mark the tile missing, then Enter
            # must offer repair actions rather than open global settings.
            time.sleep(3.2)
            self.input('click', self.tile())
            self.input('enter')
            time.sleep(.5)
            image = self.evidence / 'missing-target-actions.png'
            subprocess.run(['spectacle', '-b', '-n', '-f', '-o', str(image)], check=True, timeout=12,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            self.input('escape')
            replacement = self.desktop / 'Everyday Replacement.txt'
            replacement.write_text('Replacement remains unchanged\n')
            expected = self.fingerprint(replacement)
            assert self.call('RepairItem', '(sss)', (self.fence, url, replacement.as_uri()))
            self.wait(lambda: unquote(replacement.as_uri()) in list(map(unquote, self.items())), 'repair replaces missing reference')
            self.wait(lambda: replacement.name not in self.record()['names'], 'repaired desktop item is owned once')
            assert unquote(url) not in list(map(unquote, self.items()))
            assert self.call('RemoveItem', '(ss)', (self.fence, replacement.as_uri()))
            self.loose(replacement.name)
            assert self.fingerprint(replacement) == expected
            repaired = {'replacement': str(replacement), 'fingerprint': expected, 'removeKeptOriginal': True,
                        'menuScreenshot': str(image), 'scope': 'real keyboard menu capture plus public repair/remove operations; chooser navigation not automated'}
        # This is an observation, deliberately NOT an auto-repair requirement.
        return {'operation': 'external deletion' if deletion else 'external rename',
                'oldUrl': url, 'newPath': str(target) if target else None, 'fingerprintBefore': before,
                'oldReferenceRetained': unquote(url) in list(map(unquote, items)),
                'newReferencePresent': target is not None and unquote(target.as_uri()) in list(map(unquote, items)),
                'native': self.record(), 'state': state,
                'explicitRepair': repaired,
                'policy': 'No assertion of automatic repair/removal; filesystem and native model changes asserted'}

    def accessibility(self):
        # This distro's AT-SPI launcher uses dbus-broker, which needs systemd's
        # user manager. A disposable host deliberately has none. Start an
        # explicit private accessibility bus, never the real session's bus.
        self.stop_helper()
        socket = Path(os.environ['XDG_RUNTIME_DIR']) / 'picker-a11y'
        address = 'unix:path=' + str(socket)
        # The registry is bus-activated and must inherit this address too.
        os.environ['AT_SPI_BUS_ADDRESS'] = address
        self.a11y_bus = subprocess.Popen(['dbus-daemon', '--nofork',
            '--config-file=/usr/share/defaults/at-spi2/accessibility.conf', '--address=' + address])
        assert os.getpgid(self.a11y_bus.pid) == os.getpgrp()
        self.wait(lambda: socket.exists(), 'private accessibility bus')
        os.environ['QT_LINUX_ACCESSIBILITY_ALWAYS_ON'] = '1'
        import gi
        gi.require_version('Atspi', '2.0')
        from gi.repository import Atspi
        self.atspi = Atspi
        os.chdir(self.home)
        self.fence = self.start_helper()

    def ui_nodes(self):
        desktop = self.atspi.get_desktop(0)
        nodes = []
        def walk(node, depth=0):
            if node is None or depth > 25 or len(nodes) > 600:
                return
            if node.get_state_set().contains(self.atspi.StateType.SHOWING):
                nodes.append(node)
            for i in range(node.get_child_count()):
                walk(node.get_child_at_index(i), depth + 1)
        for i in range(desktop.get_child_count()):
            app = desktop.get_child_at_index(i)
            if app.get_process_id() == self.helper.pid:
                walk(app)
        return nodes

    def ui_button(self, name):
        nodes = [n for n in self.ui_nodes() if n.get_name() == name
                 and n.get_role() == self.atspi.Role.PUSH_BUTTON]
        return nodes[0] if len(nodes) == 1 else None

    def ui_click(self, name):
        from gi.repository import Gio, GLib
        node = self.wait(lambda: self.ui_button(name), 'visible button: ' + name)
        assert node.get_state_set().contains(self.atspi.StateType.SENSITIVE)
        rect = node.get_component_iface().get_extents(self.atspi.CoordType.SCREEN)
        top = node
        while top.get_role() not in (self.atspi.Role.DIALOG, self.atspi.Role.FRAME):
            top = top.get_parent()
            assert top is not None
        origin = top.get_component_iface().get_extents(self.atspi.CoordType.SCREEN)
        # Wayland does not expose a window's global position to the client.
        # Translate its AT-SPI-relative position with a read-only private KWin
        # probe, rather than clicking the bogus client-side global coordinates.
        probe = self.home / 'picker-window.js'
        probe.write_text('print("SECTOR_PICKER_WINDOWS " + JSON.stringify(workspace.windowList()'
            '.filter(w => w.pid === ' + str(self.helper.pid) + ')'
            '.map(w => ({caption:w.caption, x:w.clientGeometry.x,y:w.clientGeometry.y,'
            'width:w.clientGeometry.width,height:w.clientGeometry.height}))));')
        def kwin(method, signature, values):
            return self.bus.call_sync('org.kde.KWin', '/Scripting', 'org.kde.kwin.Scripting', method,
                GLib.Variant(signature, values), None, Gio.DBusCallFlags.NO_AUTO_START, 3000, None).unpack()
        kwin('unloadScript', '(s)', ('sector-picker-probe',))
        offset = len(self.log.read_text())
        script_id = kwin('loadScript', '(ss)', (str(probe), 'sector-picker-probe'))[0]
        assert script_id >= 0
        self.bus.call_sync('org.kde.KWin', f'/Scripting/Script{script_id}', 'org.kde.kwin.Script', 'run',
            None, None, Gio.DBusCallFlags.NO_AUTO_START, 3000, None)
        def windows():
            rows = [line.split('SECTOR_PICKER_WINDOWS ', 1)[1]
                    for line in self.log.read_text()[offset:].splitlines() if 'SECTOR_PICKER_WINDOWS ' in line]
            return json.loads(rows[-1]) if rows else None
        candidates = [w for w in self.wait(windows, 'private window geometry')
                      if w['caption'].startswith(top.get_name())]
        kwin('unloadScript', '(s)', ('sector-picker-probe',))
        assert len(candidates) == 1, candidates
        window = candidates[0]
        point = {'x': window['x'] + rect.x - origin.x + rect.width / 2,
                 'y': window['y'] + rect.y - origin.y + rect.height / 2}
        print('SECTOR_PICKER_BUTTON ' + json.dumps({'name': name, 'point': point, 'window': window}), flush=True)
        self.input('click', point)

    def replacement_picker(self, directory=False, cancel=False):
        kind = 'folder' if directory else 'file'
        original = self.desktop / ('Picker missing ' + kind)
        original.write_text('Private missing-reference fixture\n')
        assert self.call('AddUrls', '(sas)', (self.fence, [original.as_uri()])) == 1
        original.unlink()
        replacement = self.desktop / ('Picker replacement ' + kind)
        if not replacement.exists():
            if directory:
                replacement.mkdir()
                (replacement / 'nested.txt').write_text('Keep folder contents\n')
            else:
                replacement.write_text('Keep file contents\n')
        before = self.fingerprint(replacement)
        time.sleep(3.2)
        self.input('click', self.tile())
        self.input('enter')
        time.sleep(.4)
        self.ui_click('Choose replacement ' + kind + '…')
        title = 'Choose replacement ' + kind
        self.wait(lambda: any(n.get_name() == title for n in self.ui_nodes()), 'replacement picker visible')
        tree = [
            {'name': n.get_name(), 'role': n.get_role_name(),
             'focused': n.get_state_set().contains(self.atspi.StateType.FOCUSED)}
            for n in self.ui_nodes()]
        image = self.evidence / ('picker-' + kind + ('-cancel' if cancel else '-accept') + '.png')
        image.with_suffix('.json').write_text(json.dumps(tree, indent=2) + '\n')
        subprocess.run(['spectacle', '-b', '-n', '-f', '-o', str(image)], check=True, timeout=12,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if cancel:
            self.ui_click('Cancel')
            self.wait(lambda: not any(n.get_name() == title for n in self.ui_nodes()), 'picker closed')
            assert list(map(unquote, self.items())) == [unquote(original.as_uri())]
        else:
            fields = [n for n in self.ui_nodes() if n.get_role() == self.atspi.Role.TEXT
                      and n.get_state_set().contains(self.atspi.StateType.EDITABLE)
                      and n.get_parent().get_name() == 'Name:']
            assert len(fields) == 1, 'Expected one editable filename field'
            assert fields[0].get_component_iface().grab_focus()
            self.wait(lambda: fields[0].get_state_set().contains(self.atspi.StateType.FOCUSED), 'filename focus')
            assert fields[0].get_editable_text_iface().set_text_contents(str(replacement))
            self.ui_click('Open')
            self.wait(lambda: list(map(unquote, self.items())) == [unquote(replacement.as_uri())],
                      'picker selection repaired reference')
            self.wait(lambda: replacement.name not in self.record()['names'], 'replacement is suppressed')
            self.stop_helper()
            self.fence = self.start_helper()
            assert list(map(unquote, self.items())) == [unquote(replacement.as_uri())]
        assert self.fingerprint(replacement) == before
        return {'kind': kind, 'cancelled': cancel, 'screenshot': str(image),
                'replacement': str(replacement), 'fingerprint': before,
                'input': 'real pointer buttons and missing-item Enter; private AT-SPI focuses/fills path field'}

    def run(self):
        self.compile_input()
        self.check('create-private-fixtures', self.fixtures)
        assert hasattr(self, 'before'), 'Fixture setup incomplete'
        subprocess.run(['update-desktop-database', str(Path(os.environ['XDG_DATA_HOME']) / 'applications')],
                       check=True, timeout=30)
        subprocess.run(['kbuildsycoca6', '--noincremental'], check=True, timeout=30)
        # KIO default dispatch alone is insufficient: the portal also requires
        # the application in GIO's registered/recommended MIME candidates.
        from gi.repository import Gio
        recommended = [app.get_id() for app in Gio.AppInfo.get_recommended_for_type('text/plain')]
        assert 'everyday-opener.desktop' in recommended, recommended
        assert Gio.AppInfo.get_default_for_type('text/plain', False).get_id() == 'everyday-opener.desktop'
        self.start_shell()
        self.wait(lambda: sorted(self.record().get('names', [])) == self.all_names, 'all everyday fixtures listed')
        # Require double-click even if inherited system settings prefer single-click.
        self.script('var d=desktops()[0];d.currentConfigGroup=["General"];d.writeConfig("previews",false);d.reloadConfig();')
        self.fence = self.start_helper()
        for name in ('Everyday Folder', 'Everyday Link.desktop'):
            if name == 'Everyday Folder':
                self.check('helper-startup-hover-preserves-focus', self.helper_does_not_steal_focus)
            self.check('pointer-roundtrip-' + name, lambda name=name: self.transfer(name))
            self.cleanup_claims()
        for fenced in (True, False):
            self.check('double-click-' + ('fence' if fenced else 'loose'), lambda fenced=fenced: self.launch(fenced))
            self.cleanup_claims()
        for name in ('Everyday Folder', 'target.txt'):
            for fenced in (True, False):
                self.check('open-' + name + ('-fence' if fenced else '-loose'),
                           lambda name=name, fenced=fenced: self.open_target(name, fenced))
                self.cleanup_claims()
        self.check('fence-keyboard-open-rename-restart', self.fence_keyboard)
        self.cleanup_claims()
        self.check('native-keyboard-selection', self.keyboard_selection)
        self.check('native-keyboard-rename', self.keyboard_rename)
        self.native_menu()
        for deletion in (False, True):
            self.check('claimed-external-' + ('deletion' if deletion else 'rename'), lambda deletion=deletion: self.outside_change(deletion))
            self.cleanup_claims()
        self.accessibility()
        for directory in (False, True):
            for cancel in (True, False):
                passed = self.check('replacement-picker-' + ('folder' if directory else 'file')
                                   + ('-cancel' if cancel else '-accept'),
                                   lambda directory=directory, cancel=cancel: self.replacement_picker(directory, cancel))
                if not passed:
                    self.input('escape')
                self.cleanup_claims()
        self.check('fixture-fingerprints-preserved', self.same_fixtures)


def main():
    host = None
    try:
        host = EverydaySession()
        # Private config only, before starting plasmashell.
        globals_path = Path(os.environ['XDG_CONFIG_HOME']) / 'kdeglobals'
        with globals_path.open('a') as stream:
            stream.write('\n[KDE]\nSingleClick=false\n')
        host.run()
    except Exception as error:
        if host:
            host.emit('harness', 'fail', error=f'{type(error).__name__}: {error}')
        else:
            print('SECTOR_RESULT ' + json.dumps({'success': False, 'error': str(error)}), flush=True)
            return 1
    finally:
        if host:
            try:
                host.close()
            except Exception as error:
                host.emit('cleanup', 'fail', error=str(error))
    success = not any(r['status'] == 'fail' for r in host.results)
    summary = {status: [r['check'] for r in host.results if r['status'] == status] for status in ('pass', 'fail', 'untested')}
    result = dict(success=success, everyday=summary, evidence=str(host.evidence / '28-everyday-checks.json'))
    (host.evidence / '28-everyday-result.json').write_text(json.dumps(result, indent=2) + '\n')
    print('SECTOR_RESULT ' + json.dumps(result), flush=True)
    return 0 if success else 1


if __name__ == '__main__':
    sys.exit(main())
