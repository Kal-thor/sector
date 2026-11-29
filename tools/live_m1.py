#!/usr/bin/env python3
"""Live M1 checks. Helper must run with an isolated --config. Prints JSON per step."""
import json, subprocess, sys, time
from pathlib import Path
import os as _os
VINPUT=_os.environ.get('SECTOR_VINPUT',_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'vinput.py'))
E = Path(__file__).resolve().parent.parent / "evidence" / "m1"
VIN = VINPUT
def call(m, *a):
    return subprocess.check_output(["qdbus6","io.github.kal_thor.sector","/Fences","io.github.kal_thor.sector."+m,*a],text=True).strip()
def doc(): return json.loads(call("State"))
def fence(): return doc()["fences"][0]
def pointer(*c): subprocess.run(["timeout","20","python3",VIN,*c],check=True)
def shot(n): subprocess.run(["timeout","15","spectacle","-b","-n","-f","-o",str(E/(n+".png"))],check=True)
def drag(x1,y1,x2,y2,steps=25): pointer(f"move {x1} {y1}","sleep 0.2","down","sleep 0.2",f"glide {x2} {y2} {steps}","sleep 0.3","up","sleep 0.6")
def report(step, ok, **kw):
    print(json.dumps({"step":step,"pass":ok,**kw}),flush=True)
    with open(E/"live-results.jsonl","a") as f: f.write(json.dumps({"step":step,"pass":ok,**kw})+"\n")
step = sys.argv[1]
f = fence(); g = f["geometry"]
if step == "move":
    drag(g["x"]+60,g["y"]+18,g["x"]-140,g["y"]+82)
    n = fence()["geometry"]; report("move", abs(n["x"]-(g["x"]-200))<=3 and abs(n["y"]-(g["y"]+64))<=3, before=g, after=n)
elif step == "resize":
    drag(g["x"]+g["width"]-8,g["y"]+g["height"]-8,g["x"]+g["width"]+72,g["y"]+g["height"]+32)
    n = fence()["geometry"]; report("resize", abs(n["width"]-(g["width"]+80))<=3 and abs(n["height"]-(g["height"]+40))<=3, before=g, after=n)
elif step == "dock-left":
    drag(g["x"]+60,g["y"]+18,60-(g["x"]-g["x"])+10,g["y"]+18,30)
    pointer("move 1200 700","sleep 1.5"); shot("dock-left-collapsed")
    n = fence(); report("dock-left", n["dock"]=="left", dock=n["dock"], geometry=n["geometry"])
elif step == "undock":
    # Reveal from the handle, then drag the title back into the middle of the desktop.
    pointer(f"move 3 {g['y']+g['height']//2}","sleep 0.6")
    drag(60,g["y"]+18,700,g["y"]+60)
    n = fence(); report("undock", n["dock"]=="none", dock=n["dock"], geometry=n["geometry"])
