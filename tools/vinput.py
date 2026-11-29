#!/usr/bin/env python3
"""Synthetic input for testing Tessera in a real Wayland Plasma session.

Creates temporary uinput devices (absolute pointer + keyboard) and plays a
command script. Needs write access to /dev/uinput. Dev/test tool only.

Usage: vinput.py CMD [CMD ...]
  move X Y              jump pointer to screen pixel X,Y
  glide X Y [STEPS]     move smoothly from current position (default 30 steps)
  down [left|right]     press button     up [left|right]  release button
  click [left|right]    press+release
  key NAME[+NAME...]    tap key combo, e.g. key meta, key ctrl+a, key esc
  hold NAME / release NAME   keep a key down across commands (e.g. ctrl+click multi-select)
  type TEXT             type ascii lowercase/digits/space
  sleep SECONDS
"""
import ctypes, fcntl, os, struct, sys, time

EV_SYN, EV_KEY, EV_ABS = 0, 1, 3
SYN_REPORT = 0
ABS_X, ABS_Y = 0, 1
BTN = {"left": 0x110, "right": 0x111, "middle": 0x112}
UI_SET_EVBIT, UI_SET_KEYBIT, UI_SET_ABSBIT = 0x40045564, 0x40045565, 0x40045567
UI_DEV_SETUP, UI_ABS_SETUP = 0x405C5503, 0x401C5504
UI_DEV_CREATE, UI_DEV_DESTROY = 0x5501, 0x5502

KEYS = {"esc": 1, "backspace": 14, "tab": 15, "enter": 28, "return": 28, "ctrl": 29, "shift": 42,
        "alt": 56, "space": 57, "meta": 125, "super": 125, "up": 103, "down": 108, "left": 105,
        "right": 106, "home": 102, "end": 107, "pageup": 104, "pagedown": 109, "delete": 111,
        "f1": 59, "f2": 60, "f3": 61, "f4": 62, "f5": 63, "f6": 64, "f7": 65, "f8": 66,
        "f9": 67, "f10": 68, "f11": 87, "f12": 88, "menu": 127, "minus": 12, "equal": 13, "slash": 53, "dot": 52, "comma": 51}
for i, c in enumerate("1234567890"):
    KEYS[c] = 2 + i
for row, start in (("qwertyuiop", 16), ("asdfghjkl", 30), ("zxcvbnm", 44)):
    for i, c in enumerate(row):
        KEYS[c] = start + i
CHAR = {" ": "space", "-": "minus", "=": "equal", "/": "slash", ".": "dot", ",": "comma",
        "+": "shift+equal", "*": "shift+8", "(": "shift+9", ")": "shift+0", "_": "shift+minus",
        "?": "shift+slash", ":": "shift+semicolon", "!": "shift+1"}
KEYS["semicolon"] = 39


def screen_size():
    w, h = os.environ.get("VINPUT_W"), os.environ.get("VINPUT_H")
    return (int(w), int(h)) if w and h else (1920, 1080)


class Dev:
    def __init__(self, name, keys, absolute=None, relative=None):
        self.fd = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
        fcntl.ioctl(self.fd, UI_SET_EVBIT, EV_KEY)
        for k in keys:
            fcntl.ioctl(self.fd, UI_SET_KEYBIT, k)
        if absolute:
            fcntl.ioctl(self.fd, UI_SET_EVBIT, EV_ABS)
            for code, mx in ((ABS_X, absolute[0] - 1), (ABS_Y, absolute[1] - 1)):
                fcntl.ioctl(self.fd, UI_SET_ABSBIT, code)
                fcntl.ioctl(self.fd, UI_ABS_SETUP, struct.pack("HHiiiiii", code, 0, 0, 0, mx, 0, 0, 0))
        if relative:
            fcntl.ioctl(self.fd, 0x40045564, 0x02)          # UI_SET_EVBIT EV_REL
            for code in relative:
                fcntl.ioctl(self.fd, 0x40045566, code)      # UI_SET_RELBIT
        setup = struct.pack("HHHH80sI", 0x03, 0x1234, 0x5678, 1, name.encode(), 0)
        fcntl.ioctl(self.fd, UI_DEV_SETUP, setup)
        fcntl.ioctl(self.fd, UI_DEV_CREATE)

    def emit(self, t, c, v):
        now = time.time()
        os.write(self.fd, struct.pack("qqHHi", int(now), int((now % 1) * 1e6), t, c, v))

    def syn(self):
        self.emit(EV_SYN, SYN_REPORT, 0)

    def close(self):
        fcntl.ioctl(self.fd, UI_DEV_DESTROY)
        os.close(self.fd)


def main(argv):
    w, h = screen_size()
    ptr = Dev("tessera-vinput-pointer", BTN.values(), absolute=(w, h))
    kbd = Dev("tessera-vinput-keyboard", set(KEYS.values()))
    wheel = Dev("tessera-vinput-wheel", [BTN["left"]], relative=(0x08, 0x0b))   # REL_WHEEL, REL_WHEEL_HI_RES
    time.sleep(0.8)  # let libinput/KWin pick the devices up
    pos = [w // 2, h // 2]

    def move(x, y):
        pos[:] = [int(x), int(y)]
        ptr.emit(EV_ABS, ABS_X, pos[0]); ptr.emit(EV_ABS, ABS_Y, pos[1]); ptr.syn()

    def tap(combo):
        codes = [KEYS[k] for k in combo.lower().split("+")]
        for c in codes:
            kbd.emit(EV_KEY, c, 1); kbd.syn(); time.sleep(0.02)
        for c in reversed(codes):
            kbd.emit(EV_KEY, c, 0); kbd.syn(); time.sleep(0.02)

    try:
        for cmd in argv:
            p = cmd.split(None, 1)
            op, rest = p[0], (p[1] if len(p) > 1 else "")
            a = rest.split()
            if op == "move":
                move(a[0], a[1])
            elif op == "glide":
                x0, y0 = pos; x1, y1 = int(a[0]), int(a[1]); n = int(a[2]) if len(a) > 2 else 30
                for i in range(1, n + 1):
                    move(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n); time.sleep(0.012)
            elif op in ("down", "up", "click"):
                b = BTN[a[0] if a else "left"]
                if op in ("down", "click"):
                    ptr.emit(EV_KEY, b, 1); ptr.syn(); time.sleep(0.05)
                if op in ("up", "click"):
                    ptr.emit(EV_KEY, b, 0); ptr.syn()
            elif op == "key":
                tap(rest)
            elif op in ("hold", "release"):
                kbd.emit(EV_KEY, KEYS[rest.lower()], 1 if op == "hold" else 0); kbd.syn()
            elif op == "type":
                for ch in rest:
                    combo = CHAR.get(ch) or ("shift+" + ch.lower() if ch.isupper() else ch)
                    tap(combo); time.sleep(0.01)
            elif op == "scroll":
                # scroll <hi-res units per step, negative = down> <steps> [ms between]:
                # small hi-res steps behave like smooth (trackpad-style) scrolling
                d, n = int(a[0]), int(a[1]); gap = float(a[2]) / 1000 if len(a) > 2 else 0.012
                acc = 0
                for _ in range(n):
                    wheel.emit(0x02, 0x0b, d)
                    acc += d
                    if abs(acc) >= 120:
                        wheel.emit(0x02, 0x08, int(acc / 120)); acc -= int(acc / 120) * 120
                    wheel.syn(); time.sleep(gap)
            elif op == "sleep":
                time.sleep(float(rest))
            else:
                raise SystemExit(f"unknown command: {cmd}")
            time.sleep(0.03)
    finally:
        time.sleep(0.2)
        ptr.close(); kbd.close(); wheel.close()


if __name__ == "__main__":
    main(sys.argv[1:])
