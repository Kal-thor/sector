#!/usr/bin/env python3
"""Two-output, scale and disconnect tests in host_check.py's private KWin only."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import time
from gi.repository import Gio, GLib

from everyday_session import EverydaySession, ROOT



def stored(state):
    """The saved document minus Sector's automatic per-monitor-setup layouts.
    A new setup (another scale, an output going away) is remembered on its own;
    the sectors themselves, settings, rules and named layouts must not change."""
    snapshots = state.get('snapshots', [])
    assert all(s.get('setup') for s in snapshots if not s.get('name')), snapshots
    return {**{k: v for k, v in state.items() if k != 'snapshots'},
            'named': [s for s in snapshots if s.get('name')]}

class DisplaySession(EverydaySession):
    def __init__(self):
        super().__init__()  # Verifies private HOME/bus/socket and exact KWin parent.
        assert self.home.parent.name.startswith('host-bridge-displays-')
        self.checks = []
        self.probe_offset = 0
        target = Path(os.environ['XDG_DATA_HOME']) / 'sector/qml'
        shutil.copytree(ROOT.parent / 'src/qml', target)
        tile = target / 'FenceTile.qml'
        tile.write_text(tile.read_text().replace('id: root', 'id: root\n'
            '    readonly property bool testHover: hover.hovered\n'
            '    readonly property bool testHideTimer: hideTimer.running\n'
            '    readonly property point testHoverPosition: hover.point.position'))
        qml = target / 'Desktop.qml'
        text = qml.read_text()
        probe = '''
    Timer {
        interval: 150; running: true; repeat: true
        onTriggered: {
            var rows=[];
            for(var i=0;i<fences.count;i++) {
                var f=fences.itemAt(i);if(!f)continue;
                rows.push({id:f.record.id,screen:f.record.screen,visible:f.visible,
                    x:f.x,y:f.y,width:f.width,height:f.height,shown:f.shown,
                    progress:f.progress,rect:f.visibleRect(),busy:f.busy,
                    hovered:f.testHover,hideTimer:f.testHideTimer,hoverPosition:f.testHoverPosition});
            }
            console.warn("SECTOR_DISPLAY " + JSON.stringify({output:outputName,
                width:desktopCanvas.width,height:desktopCanvas.height,
                dpr:desktopCanvas.Screen.devicePixelRatio,fences:rows}));
        }
    }
'''
        end = text.rfind('}')
        qml.write_text('import QtQuick.Window\n' + text[:end] + probe + text[end:])

    def outputs(self):
        raw = subprocess.check_output(['kscreen-doctor', '--json'], text=True, timeout=12)
        data = json.loads(raw)
        (self.evidence / 'display-config-latest.json').write_text(json.dumps(data, indent=2))
        return data['outputs']

    def configure(self, *settings):
        self.guard_input()
        subprocess.run(['kscreen-doctor', *settings], check=True, timeout=15)
        time.sleep(1)
        return self.outputs()

    def start_shell(self):
        self.log_start = len(self.log.read_text(errors='replace'))
        self.shell = subprocess.Popen(['plasmashell', '--no-respawn', '--shell-plugin', 'local.sector.testshell'])
        # Multiple containments can finish in either order; the last may be empty.
        self.wait(lambda: any(json.loads(line.split('SECTOR_BRIDGE ', 1)[1]).get('icons')
            for line in self.log.read_text()[self.log_start:].splitlines() if 'SECTOR_BRIDGE ' in line),
            'at least one native containment ready')

    def start_helper(self, observer=True):
        self.probe_offset = len(self.log.read_text())
        probe = os.environ.get('SECTOR_DISPLAY_MASK_PROBE')
        if not probe:
            return super().start_helper(observer=observer)
        old = os.environ.get('LD_PRELOAD')
        os.environ['LD_PRELOAD'] = probe
        try:
            return super().start_helper(observer=observer)
        finally:
            if old is None:
                os.environ.pop('LD_PRELOAD', None)
            else:
                os.environ['LD_PRELOAD'] = old

    def probes(self):
        values = {}
        for line in self.log.read_text()[self.probe_offset:].splitlines():
            if 'SECTOR_DISPLAY ' in line:
                record = json.loads(line.split('SECTOR_DISPLAY ', 1)[1])
                values[record['output']] = record
        return values

    def windows(self):
        source = self.home / 'display-window-probe.js'
        source.write_text('print("SECTOR_DISPLAY_WINDOWS " + JSON.stringify(workspace.windowList()'
            '.filter(w => w.pid === ' + str(self.helper.pid) + ')'
            '.map(w => ({x:w.frameGeometry.x,y:w.frameGeometry.y,width:w.frameGeometry.width,'
            'height:w.frameGeometry.height,caption:w.caption}))));'
            'print("SECTOR_DISPLAY_CURSOR " + JSON.stringify(workspace.cursorPos));')
        def call(method, signature, values):
            return self.bus.call_sync('org.kde.KWin', '/Scripting', 'org.kde.kwin.Scripting', method,
                GLib.Variant(signature, values), None, Gio.DBusCallFlags.NO_AUTO_START, 3000, None).unpack()
        call('unloadScript', '(s)', ('sector-display-probe',))
        offset = len(self.log.read_text())
        script_id = call('loadScript', '(ss)', (str(source), 'sector-display-probe'))[0]
        assert script_id >= 0
        self.bus.call_sync('org.kde.KWin', f'/Scripting/Script{script_id}', 'org.kde.kwin.Script', 'run',
            None, None, Gio.DBusCallFlags.NO_AUTO_START, 3000, None)
        def result():
            lines = [line.split('SECTOR_DISPLAY_WINDOWS ', 1)[1]
                     for line in self.log.read_text()[offset:].splitlines() if 'SECTOR_DISPLAY_WINDOWS ' in line]
            return json.loads(lines[-1]) if lines else None
        windows = self.wait(result, 'actual helper window geometry')
        call('unloadScript', '(s)', ('sector-display-probe',))
        return windows

    def input(self, action, point=None):
        self.guard_input()
        env = dict(os.environ, SECTOR_EVERYDAY_HOME=str(self.home),
                   SECTOR_EVERYDAY_WIDTH='2048', SECTOR_EVERYDAY_HEIGHT='768')
        args = [str(self.input_tool), action]
        if point:
            args += [str(point['x']), str(point['y'])]
        subprocess.run(args, check=True, env=env, timeout=8)

    def visible(self, output):
        return [f for f in self.probes().get(output, {}).get('fences', []) if f['visible']]

    def capture(self, name):
        image = self.evidence / (name + '.png')
        subprocess.run(['spectacle', '-b', '-n', '-f', '-o', str(image)], check=True, timeout=12,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return str(image)

    def phase(self, name, **details):
        self.checks.append({'check': name, **details})
        (self.evidence / 'display-checks.json').write_text(json.dumps(self.checks, indent=2) + '\n')
        print('SECTOR_DISPLAY_CHECK ' + json.dumps(self.checks[-1]), flush=True)

    def assert_layout(self, scale):
        output = next(o for o in self.outputs() if o['name'] == 'Virtual-1')
        assert output['scale'] == scale and output['enabled'], output
        self.wait(lambda: abs(self.probes().get('Virtual-1', {}).get('width', 0) * scale - 1024) <= scale,
                  'second surface follows logical output size')
        self.wait(lambda: len(self.visible('Virtual-0')) == 1 and len(self.visible('Virtual-1')) == 1,
                  'one fence per output')
        probes = self.probes()
        windows = self.windows()
        assert len(windows) == 2, windows
        assert sorted(w['x'] for w in windows) == [0, 1024], windows
        for output, expected_id in zip(('Virtual-0', 'Virtual-1'), self.fences):
            p = probes[output]
            f = self.visible(output)[0]
            assert f['id'] == expected_id and f['screen'] == output, (p, expected_id)
            assert f['x'] >= 0 and f['y'] >= 0
            assert f['x'] + f['width'] <= p['width'] and f['y'] + f['height'] <= p['height'], p
        assert abs(probes['Virtual-1']['width'] * scale - 1024) <= scale
        assert abs(probes['Virtual-1']['height'] * scale - 768) <= scale
        assert stored(json.loads(self.call('State'))) == stored(self.saved), 'Scaling changed stored layout'
        return probes, windows

    def hover_second(self):
        # The probe reports logical output-local geometry. Pointer transport uses
        # global logical coordinates, not screenshot/device pixels.
        f = self.visible('Virtual-1')[0]
        r = f['rect']
        point = {'x': 1024 + f['x'] + r['x'] + r['width'] / 2,
                 'y': f['y'] + r['y'] + r['height'] / 2}
        offset = len(self.log.read_text())
        self.input('hover', point)
        def revealed():
            records = [json.loads(line.split('SECTOR_DISPLAY ', 1)[1])
                       for line in self.log.read_text()[offset:].splitlines() if 'SECTOR_DISPLAY ' in line]
            return any(p['output'] == 'Virtual-1' and any(f['visible'] and f['progress'] == 1 and f['hovered']
                       for f in p['fences']) for p in records)
        self.wait(revealed, 'second output handle reveals during continuous hover', timeout=8)
        self.wait(lambda: self.visible('Virtual-1')[0]['progress'] == 0, 'second output handle hides')
        return point

    def run(self):
        self.compile_input()
        outputs = self.outputs()
        assert {o['name'] for o in outputs} == {'Virtual-0', 'Virtual-1'}, outputs
        self.start_shell()
        self.configure('output.Virtual-0.position.0,0', 'output.Virtual-1.position.1024,0')
        first = self.start_helper()
        second = self.call('CreateFence')
        self.fences = [first, second]
        for fence, name in zip(self.fences, ('Sector Notes.txt', 'sector notes.txt')):
            assert self.call('AddUrls', '(sas)', (fence, [(self.desktop / name).as_uri()])) == 1
        self.stop_helper()
        document = json.loads(self.config.read_text())
        for i, fence in enumerate(document['fences']):
            fence['screen'] = f'Virtual-{i}'
            fence['geometry'] = {'x': 60, 'y': 100, 'width': 320, 'height': 280}
            fence['dock'] = 'left' if i == 0 else 'right'
        self.config.write_text(json.dumps(document))
        self.start_helper()
        self.saved = json.loads(self.call('State'))
        for scale in (1.0, 1.25, 1.5, 1.0):
            self.configure(f'output.Virtual-1.scale.{scale}', 'output.Virtual-1.position.1024,0')
            probes, windows = self.assert_layout(scale)
            point = self.hover_second()
            self.phase('two-output-scale-' + str(scale), probes=probes, windows=windows,
                       hover=point, screenshot=self.capture('display-scale-' + str(scale)))
        self.configure('output.Virtual-1.disable')
        self.wait(lambda: len(self.visible('Virtual-0')) == 2, 'missing-screen fallback')
        assert len(self.windows()) == 1
        assert stored(json.loads(self.call('State'))) == stored(self.saved), 'Disconnect rewrote preferred output'
        self.phase('disconnect-fallback', probe=self.probes()['Virtual-0'], screenshot=self.capture('display-disconnected'))
        self.configure('output.Virtual-1.enable', 'output.Virtual-1.position.1024,0')
        probes, windows = self.assert_layout(1.0)
        self.hover_second()
        self.phase('reconnect-restores-output', probes=probes, windows=windows)
        self.stop_helper()
        assert stored(json.loads(self.config.read_text())) == stored(self.saved)
        self.start_helper()
        probes, windows = self.assert_layout(1.0)
        self.hover_second()
        self.phase('cold-helper-restores-outputs', probes=probes, windows=windows)
        assert len(self.call('DesktopAssignments')) == 2
        return {'success': True, 'checks': self.checks,
                'scope': 'Two virtual outputs, second-output scales 1/1.25/1.5, actual hover reveal/hide, disable/enable fallback and cold helper restart. Not physical unplug or activity isolation.'}


def main():
    host = None
    report = {'success': False}
    try:
        host = DisplaySession()
        report = host.run()
    except Exception as error:
        report = {'success': False, 'error': repr(error), 'checks': host.checks if host else []}
        if host:
            try:
                report['screenshot'] = host.capture('display-failure')
            except Exception as capture_error:
                report['capture_error'] = str(capture_error)
        raise
    finally:
        if host:
            host.close()
            (host.evidence / 'display-result.json').write_text(json.dumps(report, indent=2) + '\n')
        print('SECTOR_RESULT ' + json.dumps(report), flush=True)


if __name__ == '__main__':
    main()
