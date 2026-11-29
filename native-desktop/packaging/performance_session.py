#!/usr/bin/env python3
"""Bounded stock/Sector comparison in the disposable virtual host only."""
import json
import os
from pathlib import Path
import statistics
import subprocess
import time
import xml.etree.ElementTree as ET
from gi.repository import Gio, GLib

import migrate_config as migration
from position_session import HostSession


def process_sample(pid, allow_missing_memory=False):
    fields = Path(f'/proc/{pid}/stat').read_text().rsplit(')', 1)[1].split()
    ticks = int(fields[11]) + int(fields[12])  # proc fields 14 + 15
    memory = {'rss_mib': None, 'pss_mib': None}
    try:
        lines = Path(f'/proc/{pid}/smaps_rollup').read_text().splitlines()
    except PermissionError:
        if not allow_missing_memory:
            raise
        lines = []
        memory['memory_unavailable_reason'] = 'KWin denies smaps_rollup access; no privilege escalation'
    for line in lines:
        if line.startswith(('Rss:', 'Pss:')):
            key, value, unit = line.split()
            assert unit == 'kB'
            memory[key[:-1].lower() + '_mib'] = int(value) / 1024
    return {'cpu_ticks': ticks, **memory}


def complete_total(values):
    values = list(values)
    return None if any(v is None for v in values) else sum(values)


def complete_median(values):
    values = list(values)
    return None if any(v is None for v in values) else statistics.median(values)


def bus_call(host, destination, path, interface, method, signature='()', values=()):
    return host.bus.call_sync(destination, path, interface, method,
        GLib.Variant(signature, values), None, Gio.DBusCallFlags.NO_AUTO_START,
        3000, None).unpack()


def private_compositor(host):
    # The host launcher execs this driver as KWin's --exit-with-session child.
    # Prove that relationship and private environment before querying KWin.
    # KWin disables dumpability, so even its child cannot read /proc/PID/environ.
    assert host.home == host.home.resolve()
    assert host.home.parent.name.startswith('host-bridge-performance-')
    assert host.home.name == 'home' and not os.environ.get('DISPLAY')
    for key in ('XDG_CONFIG_HOME', 'XDG_DATA_HOME', 'XDG_CACHE_HOME', 'XDG_STATE_HOME'):
        assert Path(os.environ[key]).resolve().is_relative_to(host.home.parent)
    pid = os.getppid()
    root = Path(f'/proc/{pid}')
    args = root.joinpath('cmdline').read_bytes().split(b'\0')
    assert Path(os.fsdecode(args[0])).name == 'kwin_wayland' and b'--virtual' in args
    assert b'--exit-with-session' in args
    assert args[args.index(b'--socket') + 1] == b'sector-test'
    assert os.environ['DBUS_SESSION_BUS_ADDRESS']
    assert os.environ.get('WAYLAND_DISPLAY') == 'sector-test'
    dbus = ('org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus')
    owner = bus_call(host, *dbus, 'GetNameOwner', '(s)', ('org.kde.KWin',))[0]
    assert bus_call(host, *dbus, 'GetConnectionUnixProcessID', '(s)', (owner,))[0] == pid
    # Discover the installed interface on THIS private compositor, not the user bus.
    xml = bus_call(host, 'org.kde.KWin', '/Scripting',
        'org.freedesktop.DBus.Introspectable', 'Introspect')[0]
    method = ET.fromstring(xml).find("./interface[@name='org.kde.kwin.Scripting']/method[@name='isScriptLoaded']")
    assert method is not None, 'Private KWin lacks isScriptLoaded'
    assert [a.get('type') for a in method.findall('arg') if a.get('direction', 'in') == 'in'] == ['s']
    assert [a.get('type') for a in method.findall('arg') if a.get('direction') == 'out'] == ['b']
    return pid, owner


def observer_loaded(host):
    return bus_call(host, 'org.kde.KWin', '/Scripting', 'org.kde.kwin.Scripting',
        'isScriptLoaded', '(s)', ('sector-panels',))[0]


def stop_monitor(monitor):
    if monitor is not None:
        if monitor.poll() is None:
            monitor.terminate()
        try:
            monitor.wait(timeout=3)
        except subprocess.TimeoutExpired:
            monitor.kill()
            monitor.wait(timeout=3)


def main():
    host = HostSession()
    samples = []
    report = {'success': False}
    monitor = None
    compositor_verified = False
    try:
        compositor_pid, compositor_owner = private_compositor(host)
        compositor_verified = True
        assert not observer_loaded(host), 'Unexpected pre-existing private observer'
        generated = [host.desktop / f'Benchmark-{i:03d}.txt' for i in range(60)]
        for path in generated:
            path.write_text('Sector isolated benchmark fixture\n')
        host.all_names = sorted(p.name for p in host.desktop.iterdir())
        # Build real helper state through its public API, then position private
        # fixtures while it is stopped. No runtime production instrumentation.
        fences = [host.start_helper(), host.call('CreateFence'), host.call('CreateFence')]
        for i, fence in enumerate(fences):
            assert host.call('AddUrls', '(sas)', (fence, [p.as_uri() for p in generated[i*10:(i+1)*10]])) == 10
        host.stop_helper()
        document = json.loads(host.config.read_text())
        for i, fence in enumerate(document['fences']):
            fence['geometry'] = {'x': 12 + i*336, 'y': 240, 'width': 320, 'height': 430}
        host.config.write_text(json.dumps(document))

        config = Path(os.environ['XDG_CONFIG_HOME']) / 'plasma-local.sector.testshell-appletsrc'
        assert config.parent.resolve().is_relative_to(host.home.parent.resolve())
        version = subprocess.check_output(['plasmashell', '--version'], text=True).strip().split()[-1]
        active_plugin = migration.STOCK
        ids = None
        serial = 0
        # Three cyclic rotations: each case occupies three distinct slots.
        # Perfect four-slot balance would require four repeats, not three.
        case_names = ('stock', 'sector', 'sector_helper', 'sector_helper_observer')
        orders = [case_names[i:] + case_names[:i] for i in range(3)]
        for repeat, cases in enumerate(orders):
            for case in cases:
                plugin = migration.STOCK if case == 'stock' else migration.SECTOR
                if plugin != active_plugin:
                    serial += 1
                    before = config.read_bytes()
                    migration.migrate(config, ids, source_plugin=active_plugin, target_plugin=plugin,
                        plasma_version=version, backup=config.with_name(f'perf-{serial}.backup'),
                        manifest=config.with_name(f'perf-{serial}.json'),
                        expected_sha256=migration.sha256(before), write=True, offline=True)
                    active_plugin = plugin
                observer = case == 'sector_helper_observer'
                assert not observer_loaded(host), 'Observer leaked from preceding case'
                observer_evidence = {'enabled': observer, 'script_loaded': False,
                    'callback_monitor_enabled': observer,
                    'panel_geometry_calls_observed': 0}
                if observer:
                    monitor_path = host.log.parent / f'panel-observer-{repeat}.log'
                    # Capture only real KWin -> helper callbacks, never synthesize one.
                    match = (f"type='method_call',sender='{compositor_owner}',"
                             "path='/Fences',interface='io.github.kal_thor.sector',member='PanelGeometry'")
                    with monitor_path.open('w') as output:
                        monitor = subprocess.Popen(['dbus-monitor', '--address',
                            os.environ['DBUS_SESSION_BUS_ADDRESS'], '--monitor', match],
                            stdout=output, stderr=subprocess.STDOUT)
                    time.sleep(.2)
                    assert monitor.poll() is None, monitor_path.read_text()
                if case in ('sector_helper', 'sector_helper_observer'):
                    host.start_helper(observer=observer)
                    assert len(host.call('DesktopAssignments')) == 30
                start = time.monotonic()
                host.start_shell()
                ready_ms = (time.monotonic() - start) * 1000
                assert host.record()['plugin'] == plugin
                expected_count = len(host.all_names) - (30 if host.helper else 0)
                assert len(host.record()['names']) == expected_count, host.record()
                ids = [host.script('print(desktops()[0].id);')]
                host.script('''var d=desktops()[0];d.wallpaperPlugin="org.kde.color";
                    d.currentConfigGroup=["Wallpaper","org.kde.color","General"];d.writeConfig("Color","#242830");
                    d.currentConfigGroup=["General"];d.writeConfig("previews",false);d.reloadConfig();''')
                if observer:
                    host.wait(lambda: observer_loaded(host), 'panel observer script loaded')
                    host.wait(lambda: 'member=PanelGeometry' in monitor_path.read_text(),
                              'real KWin PanelGeometry callback before measurement')
                    assert monitor.poll() is None, 'Callback monitor exited unexpectedly'
                    stop_monitor(monitor)
                    observer_evidence.update(
                        panel_geometry_calls_observed=monitor_path.read_text().count('member=PanelGeometry'),
                        callback_log=str(monitor_path), monitor_stopped=monitor.poll() is not None)
                    monitor = None
                observer_evidence['script_loaded'] = observer_loaded(host)
                assert observer_evidence['script_loaded'] == observer
                # Stop instrumentation before settling/measurement. Callback evidence
                # proves emission, not the helper's handling or dynamic panel clearance.
                # The QML readiness probe stops itself after one observation.
                time.sleep(4)
                pids = {'shell': host.shell.pid, 'compositor': compositor_pid}
                if host.helper:
                    pids['helper'] = host.helper.pid
                before = {name: process_sample(pid, name == 'compositor') for name, pid in pids.items()}
                started = time.monotonic()
                time.sleep(8)
                after = {name: process_sample(pid, name == 'compositor') for name, pid in pids.items()}
                elapsed = time.monotonic() - started
                values = {}
                for name in pids:
                    values[name] = {key: after[name][key] for key in ('rss_mib', 'pss_mib')}
                    if 'memory_unavailable_reason' in after[name]:
                        values[name]['memory_unavailable_reason'] = after[name]['memory_unavailable_reason']
                    values[name]['idle_cpu_percent_one_core'] = (
                        (after[name]['cpu_ticks'] - before[name]['cpu_ticks']) /
                        os.sysconf('SC_CLK_TCK') / elapsed * 100)
                assert observer_loaded(host) == observer, 'Observer state changed during idle window'
                shell_helper = [value for name, value in values.items() if name != 'compositor']
                sample = {'case': case, 'repeat': repeat, 'shell_ready_ms': ready_ms,
                    'idle_seconds': elapsed, 'processes': values, 'pids': pids,
                    'observer': observer_evidence,
                    # Preserve the original shell/helper-only totals for comparison.
                    'total_pss_mib': sum(v['pss_mib'] for v in shell_helper),
                    'total_idle_cpu_percent_one_core': sum(v['idle_cpu_percent_one_core'] for v in shell_helper),
                    'scoped_total_pss_mib': complete_total(v['pss_mib'] for v in values.values()),
                    'scoped_total_idle_cpu_percent_one_core': sum(v['idle_cpu_percent_one_core'] for v in values.values())}
                samples.append(sample)
                samples_path = host.log.parent / 'performance-samples.json'
                samples_path.write_text(json.dumps(samples, indent=2) + '\n')
                shell_process, helper_process = host.shell, host.helper
                host.stop_shell()
                host.stop_helper()
                host.wait(lambda: not observer_loaded(host), 'observer unload after case')
                sample['cleanup'] = {'shell_stopped': shell_process.poll() is not None,
                    'helper_stopped': helper_process is None or helper_process.poll() is not None,
                    'observer_unloaded': not observer_loaded(host), 'monitor_stopped': monitor is None}
                assert all(sample['cleanup'].values())
                samples_path.write_text(json.dumps(samples, indent=2) + '\n')
                print('SECTOR_PERFORMANCE ' + json.dumps(sample), flush=True)
        summary = {}
        for case in orders[0]:
            subset = [s for s in samples if s['case'] == case]
            assert len(subset) == 3
            summary[case] = {key: complete_median(s[key] for s in subset) for key in
                ('shell_ready_ms', 'total_pss_mib', 'total_idle_cpu_percent_one_core',
                 'scoped_total_pss_mib', 'scoped_total_idle_cpu_percent_one_core')}
            summary[case]['processes'] = {name: {
                key: complete_median(s['processes'][name][key] for s in subset)
                for key in ('rss_mib', 'pss_mib', 'idle_cpu_percent_one_core')}
                for name in subset[0]['processes']}
            summary[case]['observer'] = {
                'enabled': case == 'sector_helper_observer',
                'script_loaded_per_sample': [s['observer']['script_loaded'] for s in subset],
                'panel_geometry_calls_observed_per_sample': [s['observer']['panel_geometry_calls_observed'] for s in subset],
                'unloaded_after_every_sample': all(s['cleanup']['observer_unloaded'] for s in subset)}
        assert len(samples) == 12
        report = {'success': True, 'runtimeVersion': version, 'samples': len(samples),
                  'desktopEntries': len(host.all_names), 'fences': 3, 'claimedEntries': 30,
                  'orders': orders, 'medians': summary,
                  'scope': 'Single 1024x768 virtual software-rendered output, no panel fixture; original total_* metrics are shell/helper only; compositor is the verified private KWin parent and is reported separately, scoped_total_* includes shell/helper/KWin. Compositor memory and combined PSS are null when KWin denies smaps_rollup; CPU remains measured, unavailable memory is never zero-filled. No GPU, bus/service/portal processes, or whole-session cost; not a hardware responsiveness benchmark. Readiness polling is 100ms. Only sector_helper_observer enables the normal panel observer; its script and real PanelGeometry call emission are checked before idle, not dynamic panel clearance or callback handling. Callback monitor stops before settling/measurement. Three cyclic orders give three distinct slots per case, not perfect four-slot balance.'}
    except Exception as error:
        report = {'success': False, 'samples': samples, 'error': str(error)}
        raise
    finally:
        cleanup = {'errors': [], 'compositor_shutdown': 'Owned by outer host_check.py after driver exit; not verified here'}
        try:
            stop_monitor(monitor)
            cleanup['monitor_stopped'] = monitor is None or monitor.poll() is not None
        except Exception as error:
            cleanup['errors'].append('monitor: ' + str(error))
        # Keep both child shutdowns independent so one failure cannot skip the other.
        for name, stop in (('helper', host.stop_helper), ('shell', host.stop_shell)):
            process = getattr(host, name)
            try:
                stop()
            except Exception as error:
                cleanup['errors'].append(name + ': ' + str(error))
                if process is not None and process.poll() is None:
                    try:
                        process.kill()
                        process.wait(timeout=6)
                    except Exception as kill_error:
                        cleanup['errors'].append(name + ' forced shutdown: ' + str(kill_error))
            cleanup[name + '_stopped'] = process is None or process.poll() is not None
        if compositor_verified:
            try:
                cleanup['observer_unloaded'] = not observer_loaded(host)
                if not cleanup['observer_unloaded']:
                    cleanup['errors'].append('Panel observer still loaded; outer host shutdown required')
            except Exception as error:
                cleanup['errors'].append('observer: ' + str(error))
        if cleanup['errors']:
            report['success'] = False
        report['cleanup'] = cleanup
        (host.log.parent / 'performance.json').write_text(json.dumps(report, indent=2) + '\n')
        print('SECTOR_RESULT ' + json.dumps(report), flush=True)


if __name__ == '__main__':
    main()
