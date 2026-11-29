#!/usr/bin/python3
"""Capture four-edge reveal/hide evidence; restore the original document."""
from gi.repository import Gio, GLib
import json, pathlib, subprocess, time, sys
import os as _os
VINPUT=_os.environ.get('SECTOR_VINPUT',_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'vinput.py'))
root=pathlib.Path(__file__).resolve().parents[1]
out=root/'evidence/m1'
def run(*args): return subprocess.check_output([str(a) for a in args],text=True).strip()
def call(method,*args): return run('qdbus6','io.github.kal_thor.sector','/Fences','io.github.kal_thor.sector.'+method,*args)
def state(): return json.loads(call('State'))
def pointer(x,y): run('timeout','15','python3',VINPUT,f'move {x} {y}','sleep 1.3')
def shot(name): run('timeout','15','spectacle','-b','-n','-f','-p','-o',out/(name+'.png'))
bus=Gio.bus_get_sync(Gio.BusType.SESSION,None)
def desktop(value): bus.call_sync('org.kde.KWin','/KWin','org.kde.KWin','showDesktop',GLib.Variant('(b)',(value,)),None,Gio.DBusCallFlags.NONE,3000,None)
before=state(); f=before['fences'][0]; results=[]
# Coordinates are for the currently validated 1920x1080 output; bottom clears its panel.
handles={'left':(3,532),'right':(1916,532),'top':(860,3),'bottom':(860,1030)}
try:
 desktop(True) # Keep this connection alive until the test ends.
 for edge,point in handles.items():
  if len(sys.argv)>1 and sys.argv[1] in handles and edge!=sys.argv[1]: continue
  assert call('Dock',f['id'],edge)=='true'
  pointer(600,900); shot('edge-'+edge+'-hidden')
  # Keep the virtual device alive through capture; removing it can send hover leave.
  p=subprocess.Popen(['timeout','15','python3',VINPUT,f'move {point[0]} {point[1]}','sleep 5'])
  time.sleep(2)
  shot('edge-'+edge+'-revealed')
  p.wait(timeout=10)
  pointer(600,900); shot('edge-'+edge+'-rehidden')
  if '--selection' in sys.argv:
   boxes={'left':(100,420,300,560),'right':(1490,400,1520,560),'top':(650,100,720,250),'bottom':(650,800,780,940)}
   run('/usr/bin/python3',root/'tools/hold_drag.py',*boxes[edge],out/('edge-'+edge+'-selection.png'))
  assert state()['fences'][0]['dock']==edge
  results.append({'edge':edge,'dock_state_verified':True,'visual_verification':'pending','handle':point})
finally:
 call('Dock',f['id'],f['dock']); time.sleep(1)
 desktop(False)
 assert state()==before
 (out/'edges-live.json').write_text(json.dumps(results,indent=2)+'\n')
print('Captured',len(results),'edges; original document restored')
