import time,sys
from gi.repository import Gio,GLib
bus=Gio.bus_get_sync(Gio.BusType.SESSION,None)
def d(v): bus.call_sync('org.kde.KWin','/KWin','org.kde.KWin','showDesktop',GLib.Variant('(b)',(v,)),None,Gio.DBusCallFlags.NONE,3000,None)
try:
    d(True); time.sleep(float(sys.argv[1]))
finally:
    d(False)
