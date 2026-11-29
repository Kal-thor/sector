#!/usr/bin/env python3
"""Real-panel dynamic-clearance regression; ONLY host_check.py --panels.

All mutation is in a guarded disposable host. Instrumentation shadows the helper's
QML only in its private XDG_DATA_HOME. No synthetic PanelGeometry calls are made.
Panel API reference: https://develop.kde.org/docs/plasma/scripting/api/
"""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

from gi.repository import Gio, GLib
from everyday_session import EverydaySession, ROOT


class PanelSession(EverydaySession):
    def __init__(self):
        assert Path(os.environ['HOME']).parent.name.startswith('host-bridge-panels-')
        super().__init__()  # Includes exact private-bus KWin direct-parent guard.
        self.panel = None
        self.report = self.evidence / '43-panel-checks.json'
        self.samples = []
        self.pointer = None

    def compile_input(self):
        # Keep one fake-input device alive across enter/leave. Destroying it
        # after each move can leave Qt's per-device HoverHandler state stale.
        super().compile_input()
        source = (ROOT / 'tests/everyday-input.c').read_text()
        old = '    if(pointer) {\n'
        assert source.count(old) == 1
        source = source.replace(old, '''    if(pointer) {
        char px[64],py[64];setbuf(stdout,NULL);
        while(scanf("%63s %63s",px,py)==2) {
        argv[2]=px;argv[3]=py;
''')
        old = '    } else if(!strcmp(argv[1],"rename")) {'
        assert source.count(old) == 1
        source = source.replace(old, '        printf("moved\\n");\n        }\n' + old)
        path = self.evidence / '43-panel-input.c'
        path.write_text(source)
        import shlex
        flags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', '--libs', 'wayland-client'], text=True))
        self.input_tool = self.home / '43-panel-input'
        subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', str(path),
            str(self.home / 'fake-input-client.c'), '-I', str(self.home), *flags,
            '-o', str(self.input_tool)], check=True)

    def input(self, action, point=None):
        self.guard_input()
        assert action == 'move' and point is not None
        if self.pointer is None:
            self.pointer = subprocess.Popen([str(self.input_tool), 'move', '0', '0'],
                env=dict(os.environ, SECTOR_EVERYDAY_HOME=str(self.home)),
                stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
        import select
        self.pointer.stdin.write(str(point['x']) + ' ' + str(point['y']) + '\n')
        self.pointer.stdin.flush()
        assert select.select([self.pointer.stdout], [], [], 3)[0], 'Pointer acknowledgement timeout'
        assert self.pointer.stdout.readline().strip() == 'moved'

    def close(self):
        try:
            if self.pointer is not None:
                self.pointer.stdin.close()
                self.pointer.wait(timeout=4)
        finally:
            super().close()

    def emit(self, name, status, **details):
        entry = dict(check=name, status=status, **details)
        self.results.append(entry)
        print('SECTOR_PANELS ' + json.dumps(entry), flush=True)
        self.report.write_text(json.dumps(self.results, indent=2) + '\n')

    def check(self, name, function):
        try:
            self.emit(name, 'pass', evidence=function())
            return True
        except Exception as error:
            try:
                image = self.screenshot('failure-' + name)
            except Exception as capture_error:
                image = str(capture_error)
            self.emit(name, 'fail', error=f'{type(error).__name__}: {error}',
                      screenshot=image, qml=self.qml_record(), state=self.safe_state())
            return False

    def instrument(self):
        target = Path(os.environ['XDG_DATA_HOME']) / 'sector/qml'
        assert target.resolve().is_relative_to(self.home.parent)
        shutil.copytree(ROOT.parent / 'src/qml', target)
        path = target / 'Desktop.qml'
        text = path.read_text()
        text = text.replace('fencesBackend.updateMask(outputName,regions);',
            'console.warn("SECTOR_PANEL_MASK "+JSON.stringify({time:Date.now(),regions:regions}));'
            'fencesBackend.updateMask(outputName,regions);')
        probe = '''
    Timer {
        interval: 100; running: true; repeat: true
        onTriggered: {
            var entries=[];
            for(var i=0;i<fences.count;i++) {
                var f=fences.itemAt(i);if(!f)continue;
                var r=f.visibleRect();
                entries.push({record:f.record,visible:f.visible,shown:f.shown,
                    progress:f.progress,activeFocus:f.activeFocus,
                    bounds:{x:f.x+r.x,y:f.y+r.y,width:r.width,height:r.height}});
            }
            console.warn("SECTOR_PANEL_QML "+JSON.stringify({time:Date.now(),
                output:outputName,width:desktopCanvas.width,height:desktopCanvas.height,
                fences:entries}));
        }
    }
'''
        end = text.rfind('}')
        path.write_text(text[:end] + probe + text[end:])
        import hashlib
        inputs = [ROOT.parent / 'src/app/controller.cpp', ROOT.parent / 'src/qml/Desktop.qml',
                  ROOT.parent / 'build/src/app/sector']
        return {'privateQml': str(path), 'sourceUnmodified': True,
                'inputHashes': {str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in inputs}}

    def qml_record(self):
        lines = self.log.read_text(errors='replace').splitlines()
        for line in reversed(lines):
            if 'SECTOR_PANEL_QML ' in line:
                return json.loads(line.split('SECTOR_PANEL_QML ', 1)[1])
        return {}

    def fence_record(self):
        qml = self.qml_record()
        entries = [f for f in qml.get('fences', []) if f['record']['id'] == self.fence]
        return entries[0] if len(entries) == 1 else {}

    def kwin(self, method, signature='()', values=()):
        result = self.bus.call_sync('org.kde.KWin', '/Scripting', 'org.kde.kwin.Scripting',
            method, GLib.Variant(signature, values), None,
            Gio.DBusCallFlags.NO_AUTO_START, 3000, None).unpack()
        return result[0] if result else None

    def windows(self):
        name = 'sector-panel-inspection'
        path = self.evidence / '43-panel-window-probe.js'
        path.write_text('''var rows=[];var ws=workspace.windowList();
for(var i=0;i<ws.length;i++){var w=ws[i],g=w.frameGeometry;
rows.push({pid:w.pid,caption:w.caption,resourceClass:String(w.resourceClass),
 dock:w.dock,hidden:w.hidden,desktop:w.desktopWindow,active:w.active,
 geometry:{x:g.x,y:g.y,width:g.width,height:g.height}});}
print("SECTOR_PANEL_WINDOWS "+JSON.stringify(rows));
''')
        offset = len(self.log.read_text(errors='replace'))
        self.kwin('unloadScript', '(s)', (name,))
        ident = self.kwin('loadScript', '(ss)', (str(path), name))
        assert ident >= 0
        try:
            self.bus.call_sync('org.kde.KWin', f'/Scripting/Script{ident}', 'org.kde.kwin.Script',
                'run', None, None, Gio.DBusCallFlags.NO_AUTO_START, 3000, None)
            def rows():
                lines = self.log.read_text(errors='replace')[offset:].splitlines()
                matches = [json.loads(line.split('SECTOR_PANEL_WINDOWS ', 1)[1])
                           for line in lines if 'SECTOR_PANEL_WINDOWS ' in line]
                return matches[-1] if matches else None
            return self.wait(rows, 'KWin-origin real window geometries', timeout=4)
        finally:
            assert self.kwin('unloadScript', '(s)', (name,))
            assert not self.kwin('isScriptLoaded', '(s)', (name,))

    def screenshot(self, name):
        self.guard_input()
        path = self.evidence / ('43-panel-' + name + '.png')
        result = subprocess.run(['spectacle', '-b', '-n', '-f', '-o', str(path)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=12)
        assert result.returncode == 0 and path.exists() and path.stat().st_size, result.stdout
        return str(path)

    def panel_state(self):
        return json.loads(self.script('''var rows=[];var ps=panels();
for(var i=0;i<ps.length;i++){var p=ps[i];rows.push({id:p.id,location:p.location,
 height:p.height,length:p.length,floating:p.floating,hiding:p.hiding});}
print(JSON.stringify(rows));'''))

    def configure_panel(self, edge, floating, height, create=False):
        if create:
            assert not self.panel_state(), 'Private host already has a panel'
            self.panel = int(self.script('var p=new Panel;p.addWidget("org.kde.plasma.digitalclock");print(p.id);'))
        assert self.panel is not None
        self.script('var p=panelById(%d);p.location=%s;p.height=%d;p.floating=%s;'
                    'p.hiding="none";p.alignment="center";p.length=%d;' %
                    (self.panel, json.dumps(edge), height, str(floating).lower(),
                     1024 if edge in ('top', 'bottom') else 768))
        time.sleep(1.3)
        state = self.panel_state()
        assert len(state) == 1 and state[0]['id'] == self.panel, state
        assert state[0]['location'] == edge and state[0]['floating'] == floating, state
        assert state[0]['height'] == height and state[0]['hiding'] == 'none', state
        return state

    @staticmethod
    def intersect(a, b):
        return (min(a['x'] + a['width'], b['x'] + b['width']) > max(a['x'], b['x'])
                and min(a['y'] + a['height'], b['y'] + b['height']) > max(a['y'], b['y']))

    def observe(self, phase, edge, expect_panel, capture=False):
        windows = self.windows()
        panels = [w for w in windows if w['dock'] and w['resourceClass'] == 'plasmashell' and not w['hidden']]
        assert len(panels) == (1 if expect_panel else 0), panels
        surfaces = [w for w in windows if w['pid'] == self.helper.pid and w['desktop']]
        assert len(surfaces) == 1, surfaces
        surface = surfaces[0]['geometry']
        qml = self.qml_record()
        f = self.fence_record()
        assert f and f['visible'] and f['record']['dock'] == edge, f
        assert qml['width'] == 1024 and qml['height'] == 768, qml
        assert surface == dict(x=0, y=0, width=1024, height=768), surface
        assert abs(time.time() * 1000 - qml['time']) < 1500, 'Stale QML geometry'
        bounds = dict(f['bounds'])
        bounds['x'] += surface['x']; bounds['y'] += surface['y']
        sample = dict(phase=phase, edge=edge, panelState=self.panel_state(), windows=windows,
                      qml=qml, actualVisibleBounds=bounds)
        self.samples.append(sample)
        (self.evidence / '43-panel-geometries.json').write_text(json.dumps(self.samples, indent=2) + '\n')
        assert bounds['width'] > 0 and bounds['height'] > 0, bounds
        assert bounds['x'] >= 0 and bounds['y'] >= 0, bounds
        assert bounds['x'] + bounds['width'] <= 1024 and bounds['y'] + bounds['height'] <= 768, bounds
        for panel in panels:
            assert not self.intersect(bounds, panel['geometry']), 'Visible fence overlaps REAL panel: ' + json.dumps(sample)
        # Also assert the dock tracks the actual inner edge, not a stale generous
        # margin. This catches failure to release clearance after panel removal.
        p = panels[0]['geometry'] if panels else None
        expected = {'left': p['x'] + p['width'] if p else 0,
                    'right': p['x'] if p else 1024,
                    'top': p['y'] + p['height'] if p else 0,
                    'bottom': p['y'] if p else 768}[edge]
        r = f['record']
        actual = {'left': r['x'], 'right': r['x'] + r['width'],
                  'top': r['y'], 'bottom': r['y'] + r['height']}[edge]
        assert actual == expected, f'Dock boundary {actual} != real panel inner edge {expected}'
        if capture:
            sample['screenshot'] = self.screenshot(phase)
        return sample

    def phase(self, name, edge, expect_panel=True, capture=False):
        self.input('move', {'x': 512, 'y': 384})
        assert self.call('Dock', '(ss)', (self.fence, edge))
        self.wait(lambda: self.fence_record().get('record', {}).get('dock') == edge,
                  'computed dock updates', timeout=5)
        self.wait(lambda: self.fence_record().get('progress') == 0, 'collapsed handle settles', timeout=5)
        time.sleep(.25)
        before = self.observe(name + '-collapsed', edge, expect_panel, capture)
        self.emit(name + '-clearance', 'pass', evidence=before)
        b = before['actualVisibleBounds']
        point = dict(x=b['x'] + b['width']/2, y=b['y'] + b['height']/2)
        self.input('move', point)
        self.wait(lambda: self.fence_record().get('progress') == 1, 'real pointer reveals cleared handle', timeout=5)
        revealed = self.observe(name + '-revealed', edge, expect_panel, capture)
        assert not next(w for w in revealed['windows'] if w['pid'] == self.helper.pid and w['desktop'])['active'], 'Hover stole focus'
        self.input('move', {'x': 512, 'y': 384})
        self.wait(lambda: self.fence_record().get('progress') == 0, 'real pointer re-hides fence', timeout=5)
        hidden = self.observe(name + '-rehidden', edge, expect_panel)
        return {'collapsed': before, 'revealed': revealed, 'rehidden': hidden, 'pointer': point}

    def remove_panel(self):
        assert self.panel is not None
        self.script('panelById(%d).remove();' % self.panel)
        self.wait(lambda: not self.panel_state(), 'panel removed through Plasma API', timeout=6)
        time.sleep(1.5)
        self.panel = None

    def dock_rows(self):
        return [w for w in self.windows() if w['dock'] and w['resourceClass'] == 'plasmashell']

    @staticmethod
    def on_screen(row):
        g = row['geometry']
        return (not row['hidden'] and g['width'] > 0 and g['height'] > 0
                and PanelSession.intersect(g, dict(x=0, y=0, width=1024, height=768)))

    def set_hiding(self, mode):
        self.script('panelById(%d).hiding=%s;' % (self.panel, json.dumps(mode)))
        self.wait(lambda: self.panel_state()[0]['hiding'] == mode, 'panel hiding=' + mode, timeout=5)

    def autohide(self):
        """Option A: an auto-hide panel keeps its shown footprint reserved.

        The dock boundary must equal the shown panel's inner edge while the
        panel is shown, hidden, re-shown, and after a cold helper restart while
        hidden; removing the panel must release it.
        """
        trace = []
        def snap(phase):
            rows = self.dock_rows()
            f = self.fence_record()
            entry = dict(phase=phase, docks=rows, fence=f.get('record'), time=time.time())
            trace.append(entry)
            (self.evidence / '46-autohide-trace.json').write_text(json.dumps(trace, indent=2) + '\n')
            return entry
        self.input('move', {'x': 512, 'y': 384})
        self.configure_panel('bottom', False, 44, create=self.panel is None)
        assert self.call('Dock', '(ss)', (self.fence, 'bottom'))
        self.wait(lambda: len([r for r in self.dock_rows() if self.on_screen(r)]) == 1, 'panel shown')
        shown = [r for r in self.dock_rows() if self.on_screen(r)][0]['geometry']
        inner = shown['y']
        def boundary():
            r = self.fence_record().get('record', {})
            return r.get('y', -1) + r.get('height', 0)
        self.wait(lambda: boundary() == inner, f'dock clears shown panel at {inner}', timeout=5)
        snap('shown-normal')
        self.set_hiding('autohide')
        self.wait(lambda: not any(self.on_screen(r) for r in self.dock_rows()), 'panel auto-hides', timeout=10)
        time.sleep(1)
        hidden = snap('hidden')
        assert boundary() == inner, f'hidden: boundary {boundary()} != reserved {inner}: {json.dumps(hidden)}'
        # Real pointer pressing the reveal edge. KWin edges apply pushback and
        # an activation delay, so keep pressing like a user would.
        def press_edge():
            # Arrive once, then dwell on the edge row (activation delay),
            # nudging along it; never leave the edge between nudges.
            self.input('move', {'x': 500, 'y': 740})
            for i in range(40):
                self.input('move', {'x': 500 + i, 'y': 767})
                if i % 8 == 7 and any(self.on_screen(r) for r in self.dock_rows()):
                    return True
            return any(self.on_screen(r) for r in self.dock_rows())
        # KWin keeps the hidden panel's shown frame (asserted above via the
        # trace), so the reservation already equals the revealed footprint.
        # Fake-input pointer cannot trigger KWin's edge reveal in the virtual
        # compositor (3 strategies tried, logs 46-autohide-*), so a real reveal
        # is recorded as untested rather than faked.
        hidden_frame = [r for r in hidden['docks']][0]['geometry']
        assert hidden_frame == shown, f'hidden frame {hidden_frame} != shown {shown}'
        if press_edge():
            time.sleep(.6)
            revealed = snap('revealed')
            panel = [r for r in revealed['docks'] if self.on_screen(r)][0]['geometry']
            assert boundary() == inner, f'revealed: boundary {boundary()} != {inner}'
            assert not self.intersect(self.fence_record()['bounds'], panel), 'revealed panel overlaps fence'
            self.emit('autohide-edge-reveal', 'pass')
        else:
            self.emit('autohide-edge-reveal', 'untested',
                      reason='virtual compositor did not reveal panel from fake-input edge pointer')
        self.input('move', {'x': 512, 'y': 384})
        self.wait(lambda: not any(self.on_screen(r) for r in self.dock_rows()), 'panel hidden', timeout=10)
        time.sleep(1)
        snap('rehidden')
        assert boundary() == inner, f'rehidden: boundary {boundary()} != {inner}'
        # Cold helper restart while the panel is hidden: must not need to see it shown.
        self.stop_helper()
        self.fence = self.start_helper(observer=True)
        self.wait(lambda: self.kwin('isScriptLoaded', '(s)', ('sector-panels',)), 'observer reloaded')
        self.wait(lambda: self.fence_record().get('record', {}).get('dock') == 'bottom', 'restarted QML ready')
        time.sleep(1.5)
        restarted = snap('restart-while-hidden')
        assert not any(self.on_screen(r) for r in restarted['docks']), 'panel was not hidden during restart'
        assert boundary() == inner, f'restart while hidden: boundary {boundary()} != {inner}'
        self.set_hiding('none')
        self.wait(lambda: any(self.on_screen(r) for r in self.dock_rows()), 'panel shown again')
        self.remove_panel()
        self.wait(lambda: boundary() == 768, 'clearance released after removal', timeout=5)
        snap('removed')
        return dict(reserved=inner, shownGeometry=shown, trace=str(self.evidence / '46-autohide-trace.json'))

    def run(self):
        self.compile_input()
        self.check('private-helper-qml-copy', self.instrument)
        self.start_shell()
        assert not self.panel_state(), 'Expected a panel-free private initial shell'
        self.fence = self.start_helper(observer=True)
        self.wait(lambda: self.kwin('isScriptLoaded', '(s)', ('sector-panels',)), 'production observer loaded')
        self.wait(lambda: self.fence_record(), 'instrumented private QML ready')
        self.emit('normal-observer-loaded', 'pass', privateBus=True, kwinParent=os.getppid())
        for edge in ('top', 'right', 'bottom', 'left'):
            for floating, height, suffix in ((False, 40, 'attached'), (True, 40, 'floating'), (True, 80, 'floating-resized')):
                name = edge + '-' + suffix
                def test(edge=edge, floating=floating, height=height, name=name):
                    self.configure_panel(edge, floating, height, create=self.panel is None)
                    return self.phase(name, edge, capture=height == 80)
                self.check(name, test)
        self.check('panel-removal', lambda: (self.remove_panel(), self.phase('removed', 'left', False, True))[1])
        self.check('panel-recreation', lambda: (self.configure_panel('bottom', True, 56, create=True),
                                               self.phase('recreated', 'bottom', True, True))[1])
        self.check('autohide-reserved', self.autohide)
        if self.panel is not None:
            self.remove_panel()
        self.stop_helper()
        self.wait(lambda: not self.kwin('isScriptLoaded', '(s)', ('sector-panels',)), 'observer unloaded on Quit', timeout=5)
        self.emit('observer-unloaded-on-helper-quit', 'pass')


def main():
    host = None
    try:
        host = PanelSession()
        host.run()
    except Exception as error:
        if host:
            host.emit('harness', 'fail', error=f'{type(error).__name__}: {error}')
        else:
            print('SECTOR_RESULT ' + json.dumps(dict(success=False, errors=[str(error)])), flush=True)
            return 1
    finally:
        if host:
            try:
                host.close()
            except Exception as error:
                host.emit('cleanup', 'fail', error=str(error))
    errors = [r for r in host.results if r['status'] == 'fail']
    result = dict(success=not errors, errors=errors,
                  checks={status: [r['check'] for r in host.results if r['status'] == status]
                          for status in ('pass', 'fail', 'untested')}, report=str(host.report))
    (host.evidence / '43-panel-result.json').write_text(json.dumps(result, indent=2) + '\n')
    print('SECTOR_RESULT ' + json.dumps(result), flush=True)
    return 0 if result['success'] else 1


if __name__ == '__main__':
    sys.exit(main())
