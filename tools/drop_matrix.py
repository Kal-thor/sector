#!/usr/bin/python3
"""Live native-drop matrix for the measured 1920x1080 desktop.
import os as _os
VINPUT=_os.environ.get('SECTOR_VINPUT',_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'vinput.py'))
Usage: drop_matrix.py file|folder|launcher RUN_ID
Persists each trial, stops on a failed drop, and always closes only its own helper.
"""
from gi.repository import Gio, GLib
from pathlib import Path
import hashlib, json, os, shutil, subprocess, sys, time
ROOT=Path(__file__).resolve().parents[1]; OUT=ROOT/'evidence/drop-matrix'
VIN=VINPUT
kind,run_id=sys.argv[1:3]
sources={'file':(Path(_os.environ.get('SECTOR_TEST_FILE',str(Path.home()/'Documents/sector-test.txt'))),(1696,686)),
         'folder':(Path.home()/'Documents/hermes-imports',(1588,686)),
         'launcher':(Path.home()/'Desktop/org.kde.konsole.desktop',(60,42))}
source,origin=sources[kind]
# Measured handle and destination points; bottom panel starts at y=1034.
edges={'left':((3,532),(100,500)), 'right':((1916,532),(1800,500)),
       'top':((860,3),(860,100)), 'bottom':((860,1030),(860,850))}
def run(*args): return subprocess.check_output([str(x) for x in args],text=True).strip()
def call(m,*args): return run('qdbus6','io.github.kal_thor.sector','/Fences','io.github.kal_thor.sector.'+m,*args)
def state(): return json.loads(call('State'))
def shot(name): run('timeout','15','spectacle','-b','-n','-f','-p','-o',OUT/name)
def fingerprint():
 s=source.stat(); result={'inode':s.st_ino,'size':s.st_size,'mtime_ns':s.st_mtime_ns}
 if source.is_dir():
  # Metadata-only recursive inventory: never read arbitrary user file contents.
  entries=[]
  for base,dirs,files in os.walk(source,followlinks=False):
   for name in sorted(dirs+files):
    p=Path(base)/name; st=p.lstat()
    entries.append((str(p.relative_to(source)),st.st_ino,st.st_size,st.st_mtime_ns,st.st_mode))
  result['inventory_sha256']=hashlib.sha256(json.dumps(sorted(entries)).encode()).hexdigest()
 else: result['sha256']=hashlib.sha256(source.read_bytes()).hexdigest()
 return result
bus=Gio.bus_get_sync(Gio.BusType.SESSION,None)
def desktop(value): bus.call_sync('org.kde.KWin','/KWin','org.kde.KWin','showDesktop',GLib.Variant('(b)',(value,)),None,Gio.DBusCallFlags.NONE,3000,None)
assert subprocess.run(['pgrep','-x','sector'],stdout=subprocess.DEVNULL).returncode==1
OUT.mkdir(exist_ok=True); config=OUT/f'{run_id}-{kind}.json'
assert not config.exists(),'Use a new RUN_ID to preserve earlier evidence'
shutil.copy2(ROOT/'evidence/m1/config.json',config)
before=fingerprint(); drag=None; results=[]
with (OUT/f'{run_id}-{kind}.log').open('w') as log:
 helper=subprocess.Popen([str(ROOT/'build/src/app/sector'),'--fences-file',str(config),'--no-hide-list'],stdout=log,stderr=log,env=dict(os.environ,QT_FORCE_STDERR_LOGGING='1'))
 try:
  time.sleep(2); fid=state()['fences'][0]['id']; url=source.resolve().as_uri()
  desktop(True)
  for edge,(handle,destination) in edges.items():
   for u in state()['fences'][0]['items']: assert call('RemoveItem',fid,u)=='true'
   assert call('Dock',fid,edge)=='true'
   run('timeout','12','python3',VIN,'move 1200 950','sleep 1.1')
   tag=f'{run_id}-{kind}-{edge}'
   shot(tag+'-hidden.png')
   x,y=origin; hx,hy=handle; dx,dy=destination
   # Folder View opens a preview on dwell; cross the drag threshold before it opens.
   pause='sleep 0.1' if kind=='folder' else 'sleep 0.4'
   commands=[f'move {x} {y}',pause,'down',pause,f'glide {x-16} {y+10} 5',f'glide {hx} {hy} 65','sleep 4',f'glide {dx} {dy} 10','sleep 0.4','up','sleep 1','move 1200 950']
   drag=subprocess.Popen(['timeout','20','python3',VIN,*commands])
   time.sleep(3.2); shot(tag+'-hover.png')
   rc=drag.wait(timeout=15); time.sleep(1)
   doc=state(); stored=doc['fences'][0]['items']==[url]
   unchanged=fingerprint()==before
   disk=json.loads(config.read_text())==doc
   result={'run':run_id,'kind':kind,'edge':edge,'drop_stored':stored,'source_unchanged':unchanged,'disk_matches':disk,'input_exit':rc,'hover_visual':'pending'}
   results.append(result)
   with (OUT/'results.jsonl').open('a') as f:f.write(json.dumps(result)+'\n')
   print(json.dumps(result),flush=True)
   assert rc==0 and stored and unchanged and disk,'Drop matrix failed; inspect evidence before retrying'
 finally:
  if drag is not None and drag.poll() is None: drag.wait(timeout=20)
  desktop(False)
  if helper.poll() is None: call('Quit')
  helper.wait(timeout=10)
  assert fingerprint()==before,'Source changed during test'
