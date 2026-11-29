#!/usr/bin/env python3
"""Manual-position regression in a disposable real KWin/Plasma session."""
import json
import os
from pathlib import Path
import subprocess
import time
from gi.repository import Gio, GLib

ROOT = Path(__file__).resolve().parents[1]


class HostSession:
    def __init__(self):
        self.home = Path.home()
        if not self.home.is_relative_to(ROOT / 'stage'):
            raise RuntimeError('Refusing non-disposable HOME')
        self.log = Path(os.environ['SECTOR_HOST_LOG'])
        self.desktop = self.home / 'Desktop'
        self.config = self.home / 'fences.json'
        self.bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
        self.shell = None
        self.helper = None
        self.log_start = 0
        self.phases = []
        self.all_names = sorted(p.name for p in self.desktop.iterdir())

    def wait(self, predicate, reason, timeout=20):
        deadline = time.monotonic() + timeout
        last_error = None
        while time.monotonic() < deadline:
            try:
                result = predicate()
                if result:
                    return result
            except (GLib.Error, FileNotFoundError, json.JSONDecodeError, KeyError) as error:
                last_error = str(error)
            time.sleep(.1)
        raise AssertionError(f'{reason}; last error: {last_error}; last record: {self.record()}')

    def call(self, method, signature='()', values=()):
        response = self.bus.call_sync('io.github.kal_thor.sector', '/Fences', 'io.github.kal_thor.sector', method,
            GLib.Variant(signature, values), None, Gio.DBusCallFlags.NO_AUTO_START, 3000, None).unpack()
        return response[0] if response else None

    def script(self, text):
        return self.bus.call_sync('org.kde.plasmashell', '/PlasmaShell', 'org.kde.PlasmaShell',
            'evaluateScript', GLib.Variant('(s)', (text,)), None,
            Gio.DBusCallFlags.NO_AUTO_START, 5000, None).unpack()[0].strip()

    def record(self):
        content = self.log.read_text(errors='replace')[self.log_start:]
        records = [json.loads(line.split('SECTOR_BRIDGE ', 1)[1])
                   for line in content.splitlines() if 'SECTOR_BRIDGE ' in line]
        return records[-1] if records else {}

    def start_shell(self):
        self.log_start = len(self.log.read_text(errors='replace'))
        self.shell = subprocess.Popen(['plasmashell', '--no-respawn', '--shell-plugin', 'local.sector.testshell'])
        self.wait(lambda: self.record().get('icons'), 'native containment startup')

    def stop_shell(self):
        if self.shell:
            self.shell.terminate()
            self.shell.wait(timeout=12)
            self.shell = None

    def start_helper(self, observer=False):
        arguments = [str(ROOT.parent / 'build/src/app/sector'),
            '--fences-file', str(self.config), '--no-hide-list']
        env = dict(os.environ)
        if observer:
            env.pop('PLASMA_FENCES_NO_OBSERVER', None)
        else:
            arguments.append('--no-observer')
        self.helper = subprocess.Popen(arguments, env=env)
        self.wait(lambda: bool(self.call('State')), 'helper startup')
        return json.loads(self.call('State'))['fences'][0]['id']

    def stop_helper(self, crash=False):
        if self.helper:
            if crash:
                self.helper.kill()
            else:
                self.call('Quit')
            self.helper.wait(timeout=6)
            self.helper = None

    def drag(self, source, target):
        subprocess.run([os.environ['SECTOR_POINTER_TOOL'], str(source['x']), str(source['y']),
                        str(target['x']), str(target['y'])], check=True, timeout=8)

    def assert_icons(self, expected, phase):
        self.wait(lambda: self.record().get('icons') == expected, phase)
        # Do not let a transient correct frame hide a later queued relayout/save.
        time.sleep(.5)
        assert self.record()['icons'] == expected, phase + ': unstable positions'
        self.phases.append(phase)
        print('SECTOR_POSITIONS ' + json.dumps({'phase': phase, 'icons': expected}), flush=True)

    def configure_manual(self):
        self.script('''var d=desktops()[0]; d.wallpaperPlugin="org.kde.color";
            d.currentConfigGroup=["Wallpaper","org.kde.color","General"];d.writeConfig("Color","#242830");
            d.currentConfigGroup=["General"];d.writeConfig("sortMode",-1);d.writeConfig("previews",false);d.reloadConfig();''')
        self.wait(lambda: self.record().get('sortMode') == -1, 'manual mode')
        self.wait(lambda: sorted(self.record().get('icons', {})) == self.all_names, 'all native icons ready')
        for name, target in [('Sector Notes.txt', {'x': 580, 'y': 570}),
                             ('sector notes.txt', {'x': 780, 'y': 100}),
                             ('SectorXNotes.txt', {'x': 900, 'y': 540})]:
            previous = self.record()['icons'][name]
            self.drag(previous, target)
            self.wait(lambda: self.record()['icons'][name] != previous, 'manual placement: ' + name)
        time.sleep(1)
        result = self.record()['icons']
        assert len({(p['x'], p['y']) for p in result.values()}) == len(self.all_names)
        assert self.record()['sortMode'] == -1
        self.assert_icons(result, 'manual-baseline')
        return result

    def add_migration_fixtures(self):
        self.script('''var d=desktops()[0];d.addWidget("org.kde.plasma.analogclock");
            var p=new Panel;p.location="bottom";p.height=32;
            p.addWidget("org.kde.plasma.digitalclock");''')
        time.sleep(2)

    def layout_snapshot(self):
        value = json.loads(self.script('''var result=[];var containers=desktops().concat(panels());
            for(var i=0;i<containers.length;i++) {
                var d=containers[i], widgets=d.widgets(), entries=[];
                for(var j=0;j<widgets.length;j++) {var w=widgets[j],g=w.geometry;
                    entries.push({id:w.id,type:w.type,geometry:{x:g.x,y:g.y,width:g.width,height:g.height}});}
                entries.sort(function(a,b){return a.id-b.id;});
                d.currentConfigGroup=["Wallpaper","org.kde.color","General"];
                var color=d.readConfig("Color","");
                d.currentConfigGroup=["General"];
                result.push({id:d.id,type:d.type,wallpaper:d.wallpaperPlugin,color:color,
                    sortMode:d.readConfig("sortMode",-2),previews:d.readConfig("previews",false),
                    location:d.location,widgets:entries});
            }
            result.sort(function(a,b){return a.id-b.id;});print(JSON.stringify(result));'''))
        assert value and sum(len(d['widgets']) for d in value) >= 2, 'Missing migration widget fixtures'
        for container in value:
            for widget in container['widgets']:
                assert set(widget['geometry']) == {'x', 'y', 'width', 'height'}
        return value

    def lifecycle(self, baseline):
        fence = self.start_helper()
        claimed = ['Sector Notes.txt', 'literal[1]*?.txt', 'Link.desktop']
        urls = [(self.desktop / name).as_uri() for name in claimed]
        remaining = {k: v for k, v in baseline.items() if k not in claimed}
        assert self.call('AddUrls', '(sas)', (fence, urls)) == len(urls)
        self.assert_icons(remaining, 'assigned-keeps-loose-positions')
        assert self.call('CloseFence', '(s)', (fence,))
        self.assert_icons(baseline, 'close-restores-original-positions')
        assert self.call('Reopen', '(s)', (fence,))
        self.assert_icons(remaining, 'reopen-preserves-positions')
        # Cold plasmashell reload while the helper still owns entries is the hard case.
        self.stop_shell()
        self.start_shell()
        self.assert_icons(remaining, 'cold-shell-retains-hidden-position-records')
        self.stop_helper(crash=True)
        self.assert_icons(baseline, 'helper-crash-restores-original-positions')
        self.start_helper()
        self.assert_icons(remaining, 'helper-restart-preserves-positions')
        assert self.call('Forget', '(s)', (fence,))
        self.assert_icons(baseline, 'forget-restores-original-positions')
        self.stop_helper()
        self.stop_shell()
        self.start_shell()
        self.assert_icons(baseline, 'cold-restored-shell-keeps-positions')

    def close(self):
        if self.helper:
            self.helper.terminate()
            self.helper.wait(timeout=6)
        self.stop_shell()


def main():
    host = HostSession()
    try:
        host.start_shell()
        baseline = host.configure_manual()
        host.lifecycle(baseline)
        print('SECTOR_RESULT ' + json.dumps({'success': True, 'manualPositions': host.phases}), flush=True)
    except Exception as error:
        print('SECTOR_RESULT ' + json.dumps({'success': False, 'manualPositions': host.phases, 'error': str(error)}), flush=True)
        raise
    finally:
        host.close()


if __name__ == '__main__':
    main()
