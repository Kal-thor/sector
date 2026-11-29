#!/usr/bin/python3
"""Capture a reversible live theme test with a persistent Show Desktop caller."""
from gi.repository import Gio, GLib
import pathlib, subprocess, time
root = pathlib.Path(__file__).resolve().parents[1]
evidence = root / 'evidence/m1'
def run(*args):
    return subprocess.check_output(args, text=True).strip()
bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
def desktop(value):
    bus.call_sync('org.kde.KWin', '/KWin', 'org.kde.KWin', 'showDesktop', GLib.Variant('(b)', (value,)), None, Gio.DBusCallFlags.NONE, 3000, None)
def capture(name):
    time.sleep(2)
    run('timeout', '15', 'spectacle', '-b', '-n', '-f', '-o', str(evidence/name))
original = run('kreadconfig6', '--group', 'General', '--key', 'ColorScheme')
try:
    desktop(True)
    capture('theme-before.png')
    run('plasma-apply-colorscheme', 'BreezeLight')
    capture('theme-light.png')
finally:
    run('plasma-apply-colorscheme', original)
    capture('theme-restored.png')
    desktop(False)
assert run('kreadconfig6', '--group', 'General', '--key', 'ColorScheme') == original
print('Original color scheme restored:', original)
