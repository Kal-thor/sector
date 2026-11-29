#!/usr/bin/python3
"""Real Folder View -> hidden fence drop; isolated data, no source mutation."""
from gi.repository import Gio, GLib
from pathlib import Path
import hashlib, json, shutil, subprocess, time
import os as _os
VINPUT=_os.environ.get('SECTOR_VINPUT',_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'vinput.py'))
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'evidence/recovery'
CONFIG=OUT/'config.json'
VIN=VINPUT
SOURCE=Path(_os.environ.get('SECTOR_TEST_FILE',str(Path.home()/'Documents/sector-test.txt')))
def run(*args): return subprocess.check_output([str(a) for a in args],text=True).strip()
def call(method,*args): return run('qdbus6','io.github.kal_thor.sector','/Fences','io.github.kal_thor.sector.'+method,*args)
def state(): return json.loads(call('State'))
def shot(name): run('timeout','15','spectacle','-b','-n','-f','-p','-o',OUT/name)
def fingerprint():
 s=SOURCE.stat()
 return {'sha256':hashlib.sha256(SOURCE.read_bytes()).hexdigest(),'inode':s.st_ino,'size':s.st_size,'mtime_ns':s.st_mtime_ns}
bus=Gio.bus_get_sync(Gio.BusType.SESSION,None)
def desktop(value): bus.call_sync('org.kde.KWin','/KWin','org.kde.KWin','showDesktop',GLib.Variant('(b)',(value,)),None,Gio.DBusCallFlags.NONE,3000,None)
OUT.mkdir(exist_ok=True)
assert run('pgrep','-c','-x','plasmashell')=='1'
# Never replace data belonging to a running helper.
assert subprocess.run(['pgrep','-x','sector'],stdout=subprocess.DEVNULL).returncode==1
shutil.copy2(ROOT/'evidence/m1/config.json',CONFIG)
before=fingerprint(); (OUT/'source-before.json').write_text(json.dumps(before,indent=2))
with (OUT/'drag-helper.log').open('w') as log:
 helper=subprocess.Popen([str(ROOT/'build/src/app/sector'),'--fences-file',str(CONFIG),'--no-hide-list'],stdout=log,stderr=log)
 drag=None
 try:
  time.sleep(2)
  f=state()['fences'][0]; url=SOURCE.as_uri()
  if url in f['items']: assert call('RemoveItem',f['id'],url)=='true'
  assert call('Dock',f['id'],'left')=='true'
  desktop(True)
  run('timeout','12','python3',VIN,'move 1200 900','sleep 1.2')
  shot('drag-hidden.png')
  drag=subprocess.Popen(['timeout','20','python3',VIN,'move 1696 686','sleep 0.4','down','sleep 0.4','glide 1680 680 5','glide 3 532 65','sleep 5','glide 100 500 10','sleep 0.4','up','sleep 1','move 1200 900'])
  time.sleep(3.2)
  shot('drag-hover.png')
  assert drag.wait(timeout=15)==0
  time.sleep(1)
  after=state()
  assert url in after['fences'][0]['items'], 'Drop not stored'
  assert fingerprint()==before, 'SOURCE CHANGED'
  # Capture the actual stored icon with a normal hover after the drop.
  hover=subprocess.Popen(['timeout','12','python3',VIN,'move 3 532','sleep 4'])
  time.sleep(1.5); shot('drag-after.png'); hover.wait(timeout=8)
  (OUT/'expected.json').write_text(json.dumps(after,indent=2)+'\n')
  (OUT/'drag-result.json').write_text(json.dumps({'drop_stored':True,'source_unchanged':True,'hover_visual':'pending'},indent=2)+'\n')
  print('PASS: real file drop stored; source hash, inode, size and mtime unchanged')
 finally:
  if drag is not None and drag.poll() is None: drag.wait(timeout=20)
  desktop(False)
  if helper.poll() is None: call('Quit')
  helper.wait(timeout=10)
