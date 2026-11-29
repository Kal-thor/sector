#!/usr/bin/env python3
"""Hold a desktop rubber-band drag and screenshot it mid-drag: drag.py X1 Y1 X2 Y2 out.png"""
import subprocess, sys, time
import os as _os
VINPUT=_os.environ.get('SECTOR_VINPUT',_os.path.join(_os.path.dirname(_os.path.abspath(__file__)),'vinput.py'))
x1, y1, x2, y2, out = sys.argv[1:6]
p = subprocess.Popen(["python3", VINPUT, f"move {x1} {y1}", "down",
                      f"glide {x2} {y2} 20", "sleep 3", "up", "move 900 800"])
time.sleep(1.5)
subprocess.run(["timeout", "15", "spectacle", "-b", "-n", "-f", "-o", out], check=True)
p.wait(timeout=10)
