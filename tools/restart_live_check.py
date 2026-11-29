#!/usr/bin/python3
"""Verify shell reload survival and cold helper restoration against exact JSON."""
from gi.repository import Gio, GLib
from pathlib import Path
import json, os, subprocess, time
import os as _os
VINPUT=_os.environ.get('SECTOR_VINPUT',_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'vinput.py'))
ROOT=Path(__file__).resolve().parents[1]; OUT=ROOT/'evidence/recovery'; CONFIG=OUT/'config.json'
VIN=VINPUT
def run(*args): return subprocess.check_output([str(a) for a in args],text=True).strip()
def call(method,*args): return run('qdbus6','io.github.kal_thor.sector','/Fences','io.github.kal_thor.sector.'+method,*args)
def state(): return json.loads(call('State'))
def shell_layout():
 script='var out=[]; var cs=desktops().concat(panels()); for(var i=0;i<cs.length;i++){var c=cs[i]; var ws=c.widgets(); var w=[];for(var j=0;j<ws.length;j++)w.push({id:ws[j].id,type:ws[j].type});w.sort(function(a,b){return a.id-b.id});out.push({id:c.id,widgets:w});}out.sort(function(a,b){return a.id-b.id});print(JSON.stringify(out));'
 return json.loads(run('qdbus6','org.kde.plasmashell','/PlasmaShell','org.kde.PlasmaShell.evaluateScript',script))
bus=Gio.bus_get_sync(Gio.BusType.SESSION,None)
def desktop(value): bus.call_sync('org.kde.KWin','/KWin','org.kde.KWin','showDesktop',GLib.Variant('(b)',(value,)),None,Gio.DBusCallFlags.NONE,3000,None)
def capture(name):
 desktop(True)
 hover=subprocess.Popen(['timeout','12','python3',VIN,'move 3 532','sleep 4'])
 try:
  time.sleep(1.6)
  run('timeout','15','spectacle','-b','-n','-f','-p','-o',OUT/name)
 finally:
  hover.wait(timeout=10); desktop(False)
def start(log):
 p=subprocess.Popen([str(ROOT/'build/src/app/sector'),'--fences-file',str(CONFIG),'--no-hide-list'],stdout=log,stderr=log,env=dict(os.environ,QT_FORCE_STDERR_LOGGING='1'))
 time.sleep(2); assert p.poll() is None
 return p
assert subprocess.run(['pgrep','-x','sector'],stdout=subprocess.DEVNULL).returncode==1
layout_before=shell_layout(); (OUT/'shell-before.json').write_text(json.dumps(layout_before,indent=2))
helper=None
with (OUT/'restart-helper.log').open('w') as log:
 try:
  helper=start(log)
  initial=json.loads((OUT/'expected.json').read_text()); assert state()==initial, 'Initial saved state did not restore'
  second=initial['fences'][1]['id']
  assert call('Lock',second,'true')=='true'
  assert call('RollUp',second,'true')=='true'
  third=call('CreateFence')
  assert call('Rename',third,'Closed recovery check')=='true'
  assert call('CloseFence',third)=='true'
  time.sleep(1)
  expected=state(); assert json.loads(CONFIG.read_text())==expected
  (OUT/'restart-expected.json').write_text(json.dumps(expected,indent=2)+'\n')
  capture('restart-before.png')
  run('systemctl','--user','restart','plasma-plasmashell')
  time.sleep(5)
  assert run('systemctl','--user','is-active','plasma-plasmashell')=='active'
  assert helper.poll() is None, 'Helper died with shell'
  assert state()==expected, 'Layout changed during shell restart'
  assert shell_layout()==layout_before, 'Desktop/panel widget identity changed'
  capture('restart-shell.png')
  call('Quit'); assert helper.wait(timeout=10)==0
  assert json.loads(CONFIG.read_text())==expected
  helper=start(log)
  assert state()==expected, 'Cold helper restore differs'
  capture('restart-helper.png')
  call('Quit'); assert helper.wait(timeout=10)==0
  assert json.loads(CONFIG.read_text())==expected
  results={'shell_restart_survived':True,'helper_cold_restore_equal':True,'disk_equal':True,'desktop_panel_widgets_preserved':True,'fence_count':len(expected['fences']),'visual_verification':'pending'}
  (OUT/'restart-result.json').write_text(json.dumps(results,indent=2)+'\n')
  print(json.dumps(results))
 finally:
  desktop(False)
  if helper is not None and helper.poll() is None:
   call('Quit'); helper.wait(timeout=10)
  assert run('systemctl','--user','is-active','plasma-plasmashell')=='active'
