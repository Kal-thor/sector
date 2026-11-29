#!/usr/bin/env python3
"""Stock KDE desktop + fence helper using ~/Desktop/.hidden (no Sector desktop).
Invoked ONLY by host_check.py --stock-fences inside the disposable KWin/Plasma
host; refuses anything else (EverydaySession guards)."""
import json
import os
from pathlib import Path
import subprocess
import time
from urllib.parse import unquote

from everyday_session import EverydaySession, ROOT

CLAIMED = ['Sector Notes.txt', 'literal[1]*?.txt', 'Link.desktop']
USER_LINE = 'Entry the user wrote themselves'


class StockFencesSession(EverydaySession):
    def start_helper(self, observer=False):
        # Hiding through .hidden is the point here, so no --no-hide-list.
        self.helper = subprocess.Popen([str(ROOT.parent / 'build/src/app/sector'),
                                        '--fences-file', str(self.config), '--no-observer'])
        self.wait(lambda: bool(self.call('State')), 'helper startup')
        return json.loads(self.call('State'))['fences'][0]['id']

    def hidden_file(self):
        p = self.desktop / '.hidden'
        return p.read_text() if p.exists() else None

    def names(self):
        return sorted(self.record().get('names', []))

    def check(self, label, predicate, timeout=10):
        self.wait(predicate, label, timeout=timeout)
        self.phases.append(label)
        print('SECTOR_STOCK ' + json.dumps({'phase': label, 'names': self.names(),
                                            'hidden': self.hidden_file()}), flush=True)

    def icons_match(self, expected):
        icons = self.record().get('icons', {})
        return all(icons.get(k) == v for k, v in expected.items()) and set(icons) == set(expected)

    def distinct_cells(self):
        icons = self.record().get('icons', {})
        return len({(p['x'], p['y']) for p in icons.values()}) == len(icons)

    def fences(self):
        return json.loads(self.call('State'))['fences']

    def screenshot(self, name):
        path = self.evidence / (name + '.png')
        subprocess.run(['spectacle', '-b', '-n', '-f', '-o', str(path)], timeout=20,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return path.exists()

    def bind_draw_action(self):
        # What tools/sector.sh install does: the desktop's Ctrl+right-click runs
        # the "Draw a fence" mouse action, loaded from the freshly built plugin.
        config = Path(os.environ['XDG_CONFIG_HOME']) / 'plasma-local.sector.testshell-appletsrc'
        for key, value in (('MiddleButton;NoModifier', 'org.kde.paste'),
                           ('RightButton;NoModifier', 'org.kde.contextmenu'),
                           ('RightButton;ControlModifier', 'io.github.kal_thor.sector.draw')):
            subprocess.run(['kwriteconfig6', '--file', str(config), '--group', 'ActionPlugins', '--group', '0',
                            '--key', key, value], check=True)
        plugins = str(ROOT.parent / 'build/plugins')
        os.environ['QT_PLUGIN_PATH'] = plugins + (':' + os.environ['QT_PLUGIN_PATH'] if os.environ.get('QT_PLUGIN_PATH') else '')

    def drawing(self):
        return bool(self.call('Drawing'))

    def draw_checks(self):
        before = {f['id'] for f in self.fences()}
        assert self.call('DrawFence')
        self.check('draw-mode-on', self.drawing)
        time.sleep(0.8)
        self.drag({'x': 520, 'y': 380}, {'x': 820, 'y': 580})
        self.check('drag-draws-fence', lambda: len(self.fences()) == len(before) + 1 and not self.drawing())
        drawn = next(f for f in self.fences() if f['id'] not in before)
        g = drawn['geometry']
        print('SECTOR_STOCK ' + json.dumps({'drawnGeometry': g}), flush=True)
        assert abs(g['x'] - 520) <= 4 and abs(g['y'] - 380) <= 4, g
        assert abs(g['width'] - 300) <= 6 and abs(g['height'] - 200) <= 6, g
        time.sleep(1)
        self.screenshot('stock-draw-01-name-prompt')
        self.input('escape')  # leave the name prompt; the fence keeps its default name
        time.sleep(0.5)

        count = len(self.fences())
        assert self.call('DrawFence')
        self.wait(self.drawing, 'draw mode for Esc')
        time.sleep(0.8)
        self.screenshot('stock-draw-02-overlay')
        self.input('escape')
        self.check('escape-cancels', lambda: not self.drawing())
        assert len(self.fences()) == count

        self.input('draw-shortcut')
        try:
            self.check('meta-shift-n-starts-drawing', self.drawing, timeout=8)
        except AssertionError:
            # The private KWin may not route fake keys to global shortcuts;
            # prove the registration -> action path through kglobalaccel itself.
            print('SECTOR_STOCK ' + json.dumps({'shortcutKeyInHost': 'not delivered'}), flush=True)
            from gi.repository import Gio, GLib
            self.bus.call_sync('org.kde.kglobalaccel', '/component/sector', 'org.kde.kglobalaccel.Component',
                               'invokeShortcut', GLib.Variant('(s)', ('draw-fence',)), None,
                               Gio.DBusCallFlags.NO_AUTO_START, 3000, None)
            self.check('shortcut-registered-and-wired', self.drawing, timeout=8)
        time.sleep(0.5)
        self.input('escape')
        self.wait(lambda: not self.drawing(), 'Esc after shortcut')

        self.input('ctrl-right', {'x': 700, 'y': 150})
        self.check('ctrl-right-click-starts-drawing', self.drawing, timeout=8)
        time.sleep(0.5)
        self.input('click', {'x': 700, 'y': 150})  # a click without a box cancels
        self.check('click-cancels', lambda: not self.drawing())
        assert len(self.fences()) == count

        self.input('right', {'x': 700, 'y': 150})
        time.sleep(1.5)
        assert not self.drawing(), 'plain right-click must keep the normal desktop menu'
        self.screenshot('stock-draw-03-plain-right-click-menu')
        self.input('escape')
        self.phases.append('plain-right-click-unchanged')
        assert self.call('Forget', '(s)', (drawn['id'],))

    def run(self):
        self.bind_draw_action()
        self.compile_input()
        self.start_shell()
        self.script('''var d=desktops()[0];d.currentConfigGroup=["General"];
            d.writeConfig("url","desktop:/");d.reloadConfig();''')
        self.wait(lambda: self.names() == self.all_names, 'stock desktop:/ listing')
        assert self.record().get('plugin') == 'org.kde.plasma.folder'
        baseline = self.configure_manual()
        remaining = {k: v for k, v in baseline.items() if k not in CLAIMED}
        (self.desktop / '.hidden').write_text(USER_LINE + '\n')
        time.sleep(1)

        fence = self.start_helper()
        urls = [(self.desktop / n).as_uri() for n in CLAIMED]
        assert self.call('AddUrls', '(sas)', (fence, urls)) == 3
        self.check('assigned-hidden-on-stock', lambda: self.names() == sorted(remaining))
        time.sleep(1)
        assert self.icons_match(remaining), 'loose icons moved'
        assert self.hidden_file().splitlines() == [USER_LINE] + sorted(CLAIMED), self.hidden_file()
        self.phases.append('user-line-kept')

        # Crash: the list persists (icons stay with their fence); a restart
        # reconciles without rewriting an unchanged list.
        stamp = (self.desktop / '.hidden').stat().st_mtime_ns
        self.stop_helper(crash=True)
        time.sleep(1.5)
        assert self.names() == sorted(remaining)
        fence = self.start_helper()
        time.sleep(1)
        assert (self.desktop / '.hidden').stat().st_mtime_ns == stamp
        self.check('restart-reconciles-without-churn', lambda: self.names() == sorted(remaining))

        # Real pointer drag of the first fence tile onto empty desktop releases
        # it. Stock Folder View puts a reappearing icon in its first free cell
        # (see Controller::enableDesktopHiding); other icons must not move.
        geometry = next(f['geometry'] for f in json.loads(self.call('State'))['fences'] if f['id'] == fence)
        tile = {'x': geometry['x'] + 50, 'y': geometry['y'] + 68}
        self.drag(tile, {'x': 160, 'y': 700})
        released = sorted(list(remaining) + ['Sector Notes.txt'])
        self.check('drag-out-releases', lambda: self.names() == released)
        time.sleep(1)
        icons = self.record()['icons']
        assert all(icons[k] == v for k, v in remaining.items()), 'loose icons moved on release'
        assert self.distinct_cells(), 'released icon overlaps another'
        print('SECTOR_STOCK ' + json.dumps({'releasedCell': icons['Sector Notes.txt'],
                                            'originalCell': baseline['Sector Notes.txt']}), flush=True)
        self.phases.append('release-keeps-other-icons-in-place')
        items = next(f['items'] for f in json.loads(self.call('State'))['fences'] if f['id'] == fence)
        assert sorted(map(unquote, items)) == sorted(map(unquote, urls[1:])), items

        # Close and reopen.
        assert self.call('CloseFence', '(s)', (fence,))
        self.check('close-shows-all', lambda: self.names() == self.all_names)
        time.sleep(1)
        assert all(self.record()['icons'][k] == v for k, v in remaining.items()), 'positions after close'
        assert self.distinct_cells()
        assert self.call('Reopen', '(s)', (fence,))
        self.check('reopen-hides-again', lambda: self.names() == sorted(set(self.all_names) - set(CLAIMED[1:])))
        self.draw_checks()

        # Releasing everything from the command line (used before switching
        # away/uninstalling) keeps the user's own line and the fences.
        subprocess.run([str(ROOT.parent / 'build/src/app/sector'), '--fences-file', str(self.config),
                        '--release-desktop'], check=True, timeout=15)
        self.helper.wait(timeout=8)
        self.helper = None
        self.check('release-desktop-shows-all', lambda: self.names() == self.all_names)
        assert self.hidden_file() == USER_LINE + '\n', self.hidden_file()
        assert json.loads(self.config.read_text())['fences'], 'fences kept'
        time.sleep(1)
        assert all(self.record()['icons'][k] == v for k, v in remaining.items()), 'positions after release'
        assert self.distinct_cells()
        self.phases.append('loose-icons-never-moved')


def main():
    host = StockFencesSession()
    try:
        host.run()
        print('SECTOR_RESULT ' + json.dumps({'success': True, 'stockFences': host.phases}), flush=True)
    except Exception as error:
        print('SECTOR_RESULT ' + json.dumps({'success': False, 'stockFences': host.phases,
                                             'error': str(error), 'record': host.record()}), flush=True)
        raise
    finally:
        try:
            (host.desktop / '.hidden').unlink()
        except FileNotFoundError:
            pass
        host.close()


if __name__ == '__main__':
    main()
