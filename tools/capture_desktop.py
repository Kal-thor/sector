#!/usr/bin/python3
"""Take a desktop screenshot without permanently minimizing user windows."""
from gi.repository import Gio, GLib
import subprocess, sys, time
bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
def show(value):
    bus.call_sync('org.kde.KWin', '/KWin', 'org.kde.KWin', 'showDesktop',
                  GLib.Variant('(b)', (value,)), None, Gio.DBusCallFlags.NONE, 3000, None)
try:
    show(True)
    time.sleep(1)
    subprocess.run(['timeout', '15', 'spectacle', '-b', '-n', '-f', '-p', '-o', sys.argv[1]], check=True)
finally:
    show(False)
