#!/usr/bin/env python3
"""Private-bus host scenario: real helper and real Sector containment, no real HOME."""
import json
import os
from pathlib import Path
import subprocess
import sys
import time
from urllib.parse import unquote
from gi.repository import Gio, GLib

ROOT=Path(__file__).resolve().parents[1]

def main():
    home=Path.home()
    assert home.is_relative_to(ROOT/'stage'), 'Refusing non-disposable HOME'
    log=Path(os.environ['SECTOR_HOST_LOG'])
    desktop=home/'Desktop'
    config=home/'fences.json'
    all_names=sorted(p.name for p in desktop.iterdir())
    claimed=['Sector Notes.txt','literal[1]*?.txt','Link.desktop']
    remaining=sorted(set(all_names)-set(claimed))
    urls=[(desktop/n).as_uri() for n in claimed]
    bus=Gio.bus_get_sync(Gio.BusType.SESSION,None)
    helper=None
    shell=subprocess.Popen(['plasmashell','--no-respawn','--shell-plugin','local.sector.testshell'])
    phases=[]
    def call(method,signature='()',values=()):
        result=bus.call_sync('io.github.kal_thor.sector','/Fences','io.github.kal_thor.sector',method,
            GLib.Variant(signature,values),None,Gio.DBusCallFlags.NO_AUTO_START,3000,None).unpack()
        return result[0] if result else None
    def wait(predicate,reason):
        deadline=time.monotonic()+15
        while time.monotonic()<deadline:
            try:
                if predicate():return
            except (GLib.Error, FileNotFoundError, json.JSONDecodeError):pass
            time.sleep(.1)
        raise AssertionError(reason)
    def names_equal(expected):
        records=[json.loads(line.split('SECTOR_BRIDGE ',1)[1]) for line in log.read_text(errors='replace').splitlines() if 'SECTOR_BRIDGE ' in line]
        return records and records[-1]['names']==expected
    def phase(name,expected):
        wait(lambda:names_equal(expected),name+': native visible rows did not update')
        phases.append(name)
        print('SECTOR_LIFECYCLE '+json.dumps({'phase':name,'names':expected}),flush=True)
    def start_helper():
        p=subprocess.Popen([str(ROOT.parent/'build/src/app/sector'),'--fences-file',str(config),'--no-observer','--no-hide-list'])
        wait(lambda:bool(call('State')),'helper startup')
        return p
    try:
        phase('no-helper-visible',all_names)
        helper=start_helper()
        a=json.loads(call('State'))['fences'][0]['id']
        b=call('CreateFence')
        assert call('AddUrls','(sas)',(a,urls))==3
        phase('assigned-hidden',remaining)
        # A desktop entry dropped into another fence transfers, never duplicates.
        assert call('AddUrls','(sas)',(b,[urls[0]]))==1
        doc=json.loads(call('State'))
        assert sum(urls[0] in f['items'] for f in doc['fences'])==1
        phase('fence-transfer-still-hidden',remaining)
        assert call('CloseFence','(s)',(a,))
        phase('close-restores',sorted(set(all_names)-{claimed[0]}))
        assert call('Reopen','(s)',(a,))
        phase('reopen-hides',remaining)
        assert call('RemoveItem','(ss)',(b,urls[0]))
        phase('release-restores',sorted(set(all_names)-set(claimed[1:])))
        assert call('AddUrls','(sas)',(a,[urls[0]]))==1
        phase('reassigned-hidden',remaining)
        # Path.as_uri escapes '*' while QUrl::FullyEncoded leaves it literal.
        wait(lambda:sorted(unquote(u) for f in json.loads(config.read_text())['fences'] for u in f['items'])==sorted(map(unquote,urls)),'durable assignment save')
        helper.kill();helper.wait(timeout=5);helper=None
        phase('crash-fails-open',all_names)
        helper=start_helper()
        phase('restart-reclaims',remaining)
        assert call('Forget','(s)',(a,))
        phase('forget-restores',all_names)
        pointer=os.environ.get('SECTOR_POINTER_TOOL')
        if pointer:
            def drag(source,target):
                subprocess.run([pointer,str(source['x']),str(source['y']),str(target['x']),str(target['y'])],check=True,timeout=8)
            def loose_icon():
                records=[json.loads(line.split('SECTOR_BRIDGE ',1)[1]) for line in log.read_text(errors='replace').splitlines() if 'SECTOR_BRIDGE ' in line]
                return records[-1]['icons'][claimed[0]]
            def first_item(fence):
                geometry=next(f['geometry'] for f in json.loads(call('State'))['fences'] if f['id']==fence)
                return {'x':geometry['x']+50,'y':geometry['y']+68}
            native_remaining=sorted(set(all_names)-{claimed[0]})
            time.sleep(.4)
            drag(loose_icon(),first_item(b))
            phase('pointer-desktop-to-fence',native_remaining)
            drag(first_item(b),{'x':900,'y':650})
            phase('pointer-fence-to-desktop',all_names)
            drag(loose_icon(),first_item(b))
            phase('pointer-reassign',native_remaining)
            c=call('CreateFence')
            assert call('Dock','(ss)',(c,'right'))
            drag(first_item(b),{'x':800,'y':300})
            doc=json.loads(call('State'))
            assert next(f['items'] for f in doc['fences'] if f['id']==b)==[]
            assert next(f['items'] for f in doc['fences'] if f['id']==c)==[urls[0]]
            phase('pointer-fence-transfer',native_remaining)
            # The right-docked fence is 360 px wide in the 1024 px virtual output.
            drag({'x':714,'y':first_item(c)['y']},{'x':900,'y':650})
            phase('pointer-transfer-release',all_names)
        call('Quit');helper.wait(timeout=5);helper=None
        phase('clean-stop-visible',all_names)
        print('SECTOR_RESULT '+json.dumps({'success':True,'assignmentLifecycle':phases}),flush=True)
        time.sleep(.5)
    except Exception as error:
        print('SECTOR_RESULT '+json.dumps({'success':False,'assignmentLifecycle':phases,'error':str(error)}),flush=True)
        raise
    finally:
        if helper is not None:
            helper.terminate();helper.wait(timeout=5)
        shell.terminate();shell.wait(timeout=8)

if __name__=='__main__':main()
