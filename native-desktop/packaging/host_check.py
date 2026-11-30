#!/usr/bin/env python3
"""Run Folder View in a disposable, real Plasma/KWin virtual session.

Uses a separate HOME, XDG directories, runtime directory and D-Bus session. Never
installs anything or switches the user's desktop. --baseline uses stock Folder
View code in the renamed package to validate the test host independently.
"""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
REAL_CONFIG = Path.home() / '.config/plasma-org.kde.plasma.desktop-appletsrc'
FIXTURES = ['Sector Notes.txt', 'sector notes.txt', 'SectorXNotes.txt', 'literal[1]*?.txt', 'target.txt', 'Link.desktop']


def fingerprint(directory):
    result = {}
    for name in FIXTURES:
        p = directory / name
        st = p.lstat()
        result[name] = {'inode': st.st_ino, 'size': st.st_size, 'mtime_ns': st.st_mtime_ns,
                        'symlink': os.readlink(p) if p.is_symlink() else None,
                        'sha256': hashlib.sha256(p.read_bytes()).hexdigest()}
    return result


def probe_qml(directory, evidence, baseline):
    # Test instrumentation goes only into the disposable package copy.
    expected = json.dumps(sorted(FIXTURES))
    remaining = json.dumps(sorted(['sector notes.txt', 'SectorXNotes.txt', 'target.txt']))
    claims = json.dumps([(directory / n).as_uri() for n in ['Sector Notes.txt', 'literal[1]*?.txt', 'Link.desktop']])
    return '''
    Timer {
        id: sectorAudit
        interval: 1500; running: true; repeat: true
        property int tick: 0
        property int step: 0
        function names(m) {
            var out=[];
            for(var i=0;i<m.rowCount();i++) out.push(String(m.data(m.index(i,0),Qt.UserRole+10)));
            return out.sort();
        }
        function record(phase, m) {
            console.warn("SECTOR_HOST " + JSON.stringify({phase:phase, names:names(m), selection:m.selectionCount}));
        }
        function check(actual, expected, message) {
            if(JSON.stringify(actual)!==JSON.stringify(expected)) throw new Error(message+": "+JSON.stringify(actual));
        }
        function shot(name) {
            root.grabToImage(function(result) {
                var saved=result.saveToFile(EVIDENCE + "/" + name + ".png");
                console.warn("SECTOR_CAPTURE " + JSON.stringify({name:name,saved:saved}));
            });
        }
        onTriggered: {
            try {
                tick++;
                if(tick>25) throw new Error("Folder View readiness timeout");
                var m=root.folderViewLayer ? root.folderViewLayer.model : null;
                if(!m || m.status!==Folder.FolderModel.Ready) return;
                if(step===0) {
                    check(names(m),EXPECTED,"Initial native listing mismatch");
                    record("baseline",m);shot("01-native-baseline");step++;return;
                }
                if(BASELINE) {
                    console.warn('SECTOR_RESULT {"success":true,"baselineOnly":true}');stop();return;
                }
                if(step===1) { m.excludedUrls=CLAIMS;step++;return; }
                if(step===2) {
                    check(names(m),REMAINING,"Exact exclusions mismatch");
                    record("excluded",m);shot("02-exact-exclusions");step++;return;
                }
                if(step===3) {
                    m.setSelected(0);
                    if(!m.hasSelection() || m.selectionCount!==1) throw new Error("Native selection failed");
                    record("selected",m);shot("03-native-selection");step++;return;
                }
                if(step===4) { m.clearSelection();m.excludedUrls=[];step++;return; }
                if(step===5) {
                    check(names(m),EXPECTED,"Release did not restore all entries");
                    record("released",m);shot("04-native-restored");step++;return;
                }
                console.warn('SECTOR_RESULT {"success":true,"baselineOnly":false}');stop();
            } catch(error) {
                console.warn("SECTOR_RESULT " + JSON.stringify({success:false,error:String(error)}));stop();
            }
        }
    }
'''.replace('EVIDENCE', json.dumps(str(evidence))).replace('EXPECTED', expected).replace('REMAINING', remaining).replace('CLAIMS', claims).replace('BASELINE', 'true' if baseline else 'false')


def bridge_probe(evidence, once=False):
    return '''
    Timer {
        interval: 100; running: true; repeat: true
        property string previous: ""
        property string previousImage: ""
        property int sequence: 0
        onTriggered: {
            var m=root.folderViewLayer ? root.folderViewLayer.model : null;
            if(!m || m.status!==Folder.FolderModel.Ready) return;
            var names=[];
            for(var i=0;i<m.rowCount();i++) names.push(String(m.data(m.index(i,0),Qt.UserRole+10)));
            var icons={};
            var grid=root.folderViewLayer.view.view;
            for(var j=0;j<grid.count;j++) {
                var item=grid.itemAtIndex(j);
                if(!item || item.blank || !item.iconArea) continue;
                var p=item.iconArea.mapToItem(root,item.iconArea.width/2,item.iconArea.height/2);
                icons[item.display]={x:p.x,y:p.y};
            }
            var record=JSON.stringify({names:names.sort(), exclusions:m.excludedUrls, icons:icons,
                sortMode:m.sortMode, plugin:Plasmoid.pluginName,
                selection:m.selectionCount, currentIndex:grid.currentIndex});
            if(record===previous) return;
            previous=record;
            console.warn("SECTOR_BRIDGE "+record);
            // Selection changes between two clicks must not trigger an
            // expensive software screenshot in the middle of a double-click.
            var imageState=JSON.stringify({names:names,exclusions:m.excludedUrls,icons:icons});
            if(imageState!==previousImage) {
                previousImage=imageState;sequence++;
                var path=EVIDENCE+"/bridge-"+sequence+".png";
                root.grabToImage(function(result) { result.saveToFile(path); });
            }
            if (ONCE) stop();
        }
    }
'''.replace('EVIDENCE',json.dumps(str(evidence))).replace('ONCE', 'true' if once else 'false')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--baseline', action='store_true')
    parser.add_argument('--bridge', action='store_true')
    parser.add_argument('--pointer', action='store_true', help='Also exercise native pointer drags inside the disposable host')
    parser.add_argument('--positions', action='store_true', help='Verify manual positions through claims and cold shell/helper restarts')
    parser.add_argument('--migration', action='store_true', help='Exercise offline stock/Sector migration and rollback in the disposable host')
    parser.add_argument('--everyday', action='store_true', help='Exercise everyday interactions using harmless private fixtures')
    parser.add_argument('--performance', action='store_true', help='Compare stock, Sector, and Sector with helper in the private host')
    parser.add_argument('--panels', action='store_true', help='Validate real panel clearance in the private host')
    parser.add_argument('--displays', action='store_true', help='Validate two private outputs and fractional scaling')
    parser.add_argument('--hidden-list', action='store_true', help='Spike: stock Folder View with KDE .hidden, plus Dolphin')
    parser.add_argument('--stock-fences', action='store_true', help='Stock desktop + helper hiding through .hidden')
    parser.add_argument('--quickhide-icons', action='store_true', help='Spike: hide every loose icon and put each back where it was')
    parser.add_argument('--qml-import', type=Path, default=ROOT / 'build/qml')
    args = parser.parse_args()
    if args.quickhide_icons: args.hidden_list=True
    if sum((args.migration, args.everyday, args.performance, args.panels, args.displays, args.hidden_list, args.stock_fences)) > 1:
        parser.error('Choose one extended host scenario')
    if args.everyday or args.hidden_list or args.stock_fences: args.pointer=True
    if args.panels or args.displays: args.pointer=True
    if args.performance: args.bridge=True
    if args.migration: args.positions=True
    if args.positions: args.pointer=True
    if args.pointer: args.bridge=True
    if args.pointer:
        import shlex
        build=ROOT/'build/tests'
        build.mkdir(parents=True,exist_ok=True)
        protocol=ROOT/'tests/fake-input.xml'
        subprocess.run(['wayland-scanner','client-header',str(protocol),str(build/'fake-input-client.h')],check=True)
        subprocess.run(['wayland-scanner','private-code',str(protocol),str(build/'fake-input-client.c')],check=True)
        flags=shlex.split(subprocess.check_output(['pkg-config','--cflags','--libs','wayland-client'],text=True))
        subprocess.run(['cc',str(ROOT/'tests/isolated-pointer.c'),str(build/'fake-input-client.c'),'-I',str(build),*flags,'-o',str(build/'isolated-pointer')],check=True)
    if args.baseline and args.bridge: parser.error('Choose baseline or bridge')
    mode = ('stock' if args.stock_fences else 'hidden' if args.hidden_list else 'panels' if args.panels else 'displays' if args.displays else 'performance' if args.performance else 'everyday' if args.everyday else 'migration' if args.migration
            else 'baseline' if args.baseline else 'bridge' if args.bridge else 'sector')
    run_mode = 'bridge-' + mode if mode in ('migration', 'everyday', 'performance', 'panels', 'displays', 'hidden', 'stock') else mode
    run = ROOT / 'stage' / ('host-' + run_mode + '-' + str(time.time_ns()))
    run.mkdir(parents=True)
    dirs = {k: run / k for k in ('home','config','cache','data','state','runtime','evidence')}
    # Unix-domain sockets have a short path limit; project evidence paths exceed it.
    runtime = Path(tempfile.mkdtemp(prefix='sn-', dir=os.environ.get('TMPDIR', str(Path.home()/'.hermes/cache/scratch'))))
    dirs['runtime'] = runtime
    for p in dirs.values():
        p.mkdir(mode=0o700, exist_ok=True)
    desktop = dirs['home'] / 'Desktop'
    desktop.mkdir()
    for name in FIXTURES[:-1]:
        (desktop / name).write_text('Temporary Sector host fixture: ' + name + '\n')
    (desktop / 'Link.desktop').symlink_to('target.txt')
    before = fingerprint(desktop)
    host_hash = hashlib.sha256(REAL_CONFIG.read_bytes()).hexdigest()
    pid_query = ['qdbus6','org.freedesktop.DBus','/org/freedesktop/DBus',
                 'org.freedesktop.DBus.GetConnectionUnixProcessID','org.kde.plasmashell']
    host_shell = subprocess.check_output(pid_query,text=True).strip()
    (dirs['config'] / 'user-dirs.dirs').write_text('XDG_DESKTOP_DIR=' + json.dumps(str(desktop)) + '\n')
    (dirs['config'] / 'kdeglobals').write_text('[KDE]\nLookAndFeelPackage=org.kde.breeze.desktop\n[Icons]\nTheme=breeze\n')
    package = dirs['data'] / 'plasma/plasmoids/local.sector.desktop'
    shutil.copytree(ROOT / 'stage/share/plasma/plasmoids/local.sector.desktop', package)
    if args.baseline:
        # Stock baseline must not instantiate Sector-only QML types/bindings.
        original = ROOT / 'vendor/plasma-desktop/containments/desktop/package/contents/ui/FolderView.qml'
        (package / 'contents/ui/FolderView.qml').write_text(original.read_text())
        for qml in package.rglob('*.qml'):
            qml.write_text(qml.read_text().replace('import local.sector.folder', 'import org.kde.private.desktopcontainment.folder'))
    main_qml = package / 'contents/ui/main.qml'
    text = main_qml.read_text()
    end = text.rfind('}')
    instrumentation=bridge_probe(dirs['evidence'], once=args.performance) if args.bridge else probe_qml(desktop,dirs['evidence'],args.baseline)
    main_qml.write_text(text[:end] + instrumentation + text[end:])
    stock_desktop = args.migration or args.performance or args.hidden_list or args.stock_fences
    if stock_desktop:
        # Shadow only QML in this disposable XDG_DATA_HOME. Installed files and
        # the installed stock native module remain unchanged.
        stock = dirs['data'] / 'plasma/plasmoids/org.kde.desktopcontainment'
        shutil.copytree('/usr/share/plasma/plasmoids/org.kde.desktopcontainment', stock)
        shutil.copytree('/usr/share/plasma/plasmoids/org.kde.plasma.folder',
                        dirs['data'] / 'plasma/plasmoids/org.kde.plasma.folder')
        stock_main = stock / 'contents/ui/main.qml'
        original = stock_main.read_text()
        end = original.rfind('}')
        stock_main.write_text(original[:end] + instrumentation + original[end:])
    shell = dirs['data'] / 'plasma/shells/local.sector.testshell'
    shutil.copytree('/usr/share/plasma/shells/org.kde.plasma.desktop', shell)
    meta = json.loads((shell / 'metadata.json').read_text())
    meta['KPlugin']['Id'] = 'local.sector.testshell'
    (shell / 'metadata.json').write_text(json.dumps(meta))
    defaults = shell / 'contents/defaults'
    if not stock_desktop:
        defaults.write_text(defaults.read_text().replace('Containment=org.kde.plasma.folder','Containment=local.sector.desktop'))
    (shell / 'contents/main.js').write_text('''var ds=desktopsForActivity(currentActivity());
for(var i=0;i<ds.length;i++) {var d=ds[i];d.wallpaperPlugin="org.kde.color";
d.currentConfigGroup=["Wallpaper","org.kde.color","General"];d.writeConfig("Color","#242830");
d.currentConfigGroup=["General"];d.writeConfig("url",URL);d.writeConfig("sortMode",0);
d.writeConfig("iconSize",3);d.writeConfig("previews",false);d.reloadConfig();}
'''.replace('URL', json.dumps(desktop.as_uri())))
    # No host socket or bus access; the nested compositor creates its own runtime socket.
    env = dict(os.environ)
    for key in ('DBUS_SESSION_BUS_ADDRESS','DBUS_STARTER_ADDRESS','DBUS_STARTER_BUS_TYPE',
                'DISPLAY','WAYLAND_DISPLAY','SESSION_MANAGER','XAUTHORITY','AT_SPI_BUS_ADDRESS'):
        env.pop(key, None)
    env.update(HOME=str(dirs['home']), XDG_CONFIG_HOME=str(dirs['config']),
               XDG_DATA_HOME=str(dirs['data']), XDG_CACHE_HOME=str(dirs['cache']),
               XDG_STATE_HOME=str(dirs['state']), XDG_RUNTIME_DIR=str(dirs['runtime']),
               TMPDIR=str(dirs['runtime']),
               XDG_CONFIG_DIRS='/etc/xdg', XDG_DATA_DIRS='/usr/local/share:/usr/share',
               QML_IMPORT_PATH=str(args.qml_import.resolve()), QT_QPA_PLATFORM='wayland',
               QT_QUICK_BACKEND='software', QT_FORCE_STDERR_LOGGING='1',
               XDG_CURRENT_DESKTOP='KDE', KWIN_COMPOSE='O2',
               LIBGL_ALWAYS_SOFTWARE='1', WAYLAND_DISPLAY='sector-test')
    session = run / 'session.sh'
    session.write_text('#!/bin/sh\nexec plasmashell --no-respawn --shell-plugin local.sector.testshell\n')
    if args.bridge:
        import shlex
        driver='position_session.py' if args.positions else 'assignment_session.py'
        if args.migration: driver='migration_session.py'
        if args.everyday: driver='everyday_session.py'
        if args.performance: driver='performance_session.py'
        if args.panels: driver='panel_session.py'
        if args.displays: driver='display_session.py'
        if args.hidden_list: driver='quickhide_icons_session.py' if args.quickhide_icons else 'hidden_list_session.py'
        if args.stock_fences: driver='stock_fences_session.py'
        session.write_text('#!/bin/sh\nexec /usr/bin/python3 '+shlex.quote(str(ROOT/'packaging'/driver))+'\n')
        env['SECTOR_HOST_LOG']=str(dirs['evidence']/'host.log')
        if args.pointer:
            env['SECTOR_POINTER_TOOL']=str(ROOT/'build/tests/isolated-pointer')
    session.chmod(0o700)
    cmd = ['dbus-run-session','--','kwin_wayland','--virtual','--width','1024','--height','768',
           '--socket','sector-test','--no-lockscreen','--no-global-shortcuts','--exit-with-session',str(session)]
    if args.displays:
        cmd.extend(['--output-count', '2'])
    log = dirs['evidence'] / 'host.log'
    process = None
    result = None
    try:
        with log.open('w') as output:
            process = subprocess.Popen(cmd,env=env,stdout=output,stderr=subprocess.STDOUT,start_new_session=True)
            deadline=time.monotonic()+(360 if args.performance or args.everyday or args.panels or args.displays or args.hidden_list or args.stock_fences else (240 if args.migration else (160 if args.bridge else 70)))
            while time.monotonic()<deadline:
                time.sleep(0.5)
                contents=log.read_text(errors='replace')
                for line in contents.splitlines():
                    if 'SECTOR_RESULT ' in line:
                        result=json.loads(line.split('SECTOR_RESULT ',1)[1])
                if result is not None or process.poll() is not None:
                    break
            time.sleep(1)  # allow asynchronous grabToImage callback to flush
    finally:
        if process is not None:
            try:os.killpg(process.pid,signal.SIGTERM)
            except ProcessLookupError:pass
            try:process.wait(timeout=8)
            except subprocess.TimeoutExpired:
                os.killpg(process.pid,signal.SIGKILL);process.wait(timeout=5)
        time.sleep(2)
        restored = hashlib.sha256(REAL_CONFIG.read_bytes()).hexdigest()==host_hash
        same_shell = subprocess.check_output(pid_query,text=True).strip()==host_shell
        report={'result':result,'fixtures_unchanged':before==fingerprint(desktop),
                'real_desktop_config_unchanged':restored,'real_shell_pids_unchanged':same_shell,
                'run_dir':str(run),'mode':mode}
        (dirs['evidence']/'result.json').write_text(json.dumps(report,indent=2)+'\n')
        print(json.dumps(report,indent=2))
        print('Log:',log)
        shutil.rmtree(runtime)
    if not result or not result.get('success') or not all(report[k] for k in
            ('fixtures_unchanged','real_desktop_config_unchanged','real_shell_pids_unchanged')):
        print(log.read_text(errors='replace')[-10000:])
        return 1
    images = ['01-native-baseline'] if args.baseline else ['01-native-baseline','02-exact-exclusions','03-native-selection','04-native-restored']
    if args.bridge: images=['bridge-1','bridge-2','bridge-3']
    if args.performance or args.everyday or args.hidden_list or args.stock_fences: images=['bridge-1']
    for name in images:
        path=dirs['evidence']/(name+'.png')
        if not path.exists() or path.stat().st_size==0:
            raise RuntimeError('Missing screenshot: '+str(path))
    return 0


if __name__=='__main__':
    sys.exit(main())
