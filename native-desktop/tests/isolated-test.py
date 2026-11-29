#!/usr/bin/env python3
"""Run a Qt test without touching the login session's files or bus."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory(prefix="sector-test-") as root:
    env = os.environ.copy()
    for key, name in {"HOME": "home", "XDG_CONFIG_HOME": "config", "XDG_DATA_HOME": "data", "XDG_CACHE_HOME": "cache", "XDG_STATE_HOME": "state", "XDG_RUNTIME_DIR": "runtime"}.items():
        path = Path(root) / name
        path.mkdir(mode=0o700)
        env[key] = str(path)
    desktop = Path(env["HOME"]) / "Desktop"
    desktop.mkdir()
    (Path(env["XDG_CONFIG_HOME"]) / "user-dirs.dirs").write_text(f'XDG_DESKTOP_DIR="{desktop}"\n')
    env.update(QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software")
    env.pop("DBUS_SESSION_BUS_ADDRESS", None)
    env.pop("DBUS_SESSION_BUS_PID", None)
    # No service activation: avoid detached desktop daemons inheriting CTest pipes.
    bus_config = Path(root) / "bus.conf"
    bus_config.write_text('<busconfig><type>session</type><listen>unix:tmpdir=' + root + '</listen><policy context="default"><allow send_destination="*"/><allow receive_sender="*"/><allow own="*"/></policy></busconfig>')
    result = subprocess.run(["dbus-run-session", "--config-file=" + str(bus_config), "--", *sys.argv[1:]], env=env, timeout=120)
    sys.exit(result.returncode)
