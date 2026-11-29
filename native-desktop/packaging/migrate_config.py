#!/usr/bin/env python3
"""Opt-in offline containment migration. No installation or shell control.

Only the tested Plasma 6.8.2/6.8.3 formats are supported. transform_config is pure:
bytes in, bytes out. Unknown/ambiguous KConfig syntax is rejected, not repaired.
"""
import re
import argparse
from contextlib import contextmanager
import fcntl
import hashlib
import json
import os
from pathlib import Path
import stat
import tempfile


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def _dbus_library():
    """Bind libdbus directly: no subprocesses, bus autolaunch, or activation."""
    import ctypes as c
    lib = c.CDLL('libdbus-1.so.3')
    signatures = {
        'dbus_connection_open_private': (c.c_void_p, [c.c_char_p, c.c_void_p]),
        'dbus_bus_register': (c.c_uint, [c.c_void_p, c.c_void_p]),
        'dbus_connection_set_exit_on_disconnect': (None, [c.c_void_p, c.c_uint]),
        'dbus_connection_close': (None, [c.c_void_p]),
        'dbus_connection_unref': (None, [c.c_void_p]),
        'dbus_message_new_method_call': (c.c_void_p, [c.c_char_p]*4),
        'dbus_message_set_auto_start': (None, [c.c_void_p, c.c_uint]),
        'dbus_message_append_args': (c.c_uint, [c.c_void_p, c.c_int]),
        'dbus_message_get_args': (c.c_uint, [c.c_void_p, c.c_void_p, c.c_int]),
        'dbus_message_get_type': (c.c_int, [c.c_void_p]),
        'dbus_message_unref': (None, [c.c_void_p]),
        'dbus_connection_send_with_reply_and_block': (c.c_void_p, [c.c_void_p, c.c_void_p, c.c_int, c.c_void_p]),
    }
    for name, (result, arguments) in signatures.items():
        fn = getattr(lib, name)
        fn.restype, fn.argtypes = result, arguments
    return lib


def assert_offline():
    """Require no org.kde.plasmashell owner on the explicit target session bus.

    The caller must supply the bus belonging to the selected config's session.
    Never select a private/unrelated bus to bypass a running target shell.
    NameHasOwner addresses the bus daemon with NO_AUTO_START; no shell activation.
    """
    import ctypes as c
    address = os.environ.get('DBUS_SESSION_BUS_ADDRESS')
    if not address or not address.startswith('unix:') or '\x00' in address or ';' in address:
        raise MigrationError('Explicit unix DBUS_SESSION_BUS_ADDRESS required for target session')
    try:
        lib = _dbus_library()
    except OSError as exc:
        raise MigrationError('Cannot load libdbus to verify session owner') from exc
    connection = lib.dbus_connection_open_private(address.encode(), None)
    if not connection:
        raise MigrationError('Cannot connect to target session bus')
    message = reply = None
    try:
        lib.dbus_connection_set_exit_on_disconnect(connection, 0)
        if not lib.dbus_bus_register(connection, None):
            raise MigrationError('Cannot register on target session bus')
        message = lib.dbus_message_new_method_call(b'org.freedesktop.DBus', b'/org/freedesktop/DBus',
                                                  b'org.freedesktop.DBus', b'NameHasOwner')
        if not message:
            raise MigrationError('Cannot allocate session owner query')
        lib.dbus_message_set_auto_start(message, 0)
        name = c.c_char_p(b'org.kde.plasmashell')
        if not lib.dbus_message_append_args(message, ord('s'), c.byref(name), c.c_int(0)):
            raise MigrationError('Cannot build session owner query')
        reply = lib.dbus_connection_send_with_reply_and_block(connection, message, 2000, None)
        owner = c.c_uint()
        if (not reply or lib.dbus_message_get_type(reply) != 2
                or not lib.dbus_message_get_args(reply, None, ord('b'), c.byref(owner), c.c_int(0))):
            raise MigrationError('Cannot determine plasmashell session owner')
        if owner.value:
            raise MigrationError('plasmashell is running on target bus; use an offline session')
    finally:
        if reply:
            lib.dbus_message_unref(reply)
        if message:
            lib.dbus_message_unref(message)
        lib.dbus_connection_close(connection)
        lib.dbus_connection_unref(connection)


def _path(value):
    path = Path(value)
    if not path.is_absolute() or path != path.resolve():
        raise MigrationError('Explicit absolute, canonical, non-symlink paths required')
    return path


def _signature(info):
    return (info.st_dev, info.st_ino, info.st_mode, info.st_nlink,
            info.st_uid, info.st_gid, info.st_size, info.st_mtime_ns, info.st_ctime_ns)


def _read(path):
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    with os.fdopen(fd, 'rb') as stream:
        info = os.fstat(stream.fileno())
        if not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or info.st_uid != os.getuid():
            raise MigrationError('Expected a single-link regular file owned by current user')
        data = stream.read()
        if _signature(info) != _signature(os.fstat(stream.fileno())):
            raise MigrationError('File changed while reading')
    return data, info


@contextmanager
def _lock(path):
    # Directory flock serializes this tool even across atomic inode replacements.
    fd = os.open(path.parent, os.O_RDONLY | os.O_DIRECTORY)
    try:
        try:
            fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as exc:
            raise MigrationError('Concurrent migration in this directory') from exc
        yield fd
    finally:
        os.close(fd)


def _exclusive(path, data):
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600)
    with os.fdopen(fd, 'wb') as stream:
        stream.write(data)
        stream.flush()
        os.fsync(stream.fileno())


def _replace(path, original, info, replacement, directory_fd):
    fd, name = tempfile.mkstemp(prefix='.sector-migration-', dir=path.parent)
    try:
        with os.fdopen(fd, 'wb') as stream:
            os.fchmod(stream.fileno(), stat.S_IMODE(info.st_mode))
            os.fchown(stream.fileno(), info.st_uid, info.st_gid)
            stream.write(replacement)
            stream.flush()
            os.fsync(stream.fileno())
        assert_offline()
        current, current_info = _read(path)
        if current != original or _signature(current_info) != _signature(info):
            raise MigrationError('Stale/concurrent config change; refusing replacement')
        os.replace(name, path)
        os.fsync(directory_fd)
        if _read(path)[0] != replacement:
            raise MigrationError('Post-write verification failed; preserve backup and investigate')
    finally:
        if os.path.exists(name):
            os.unlink(name)


def migrate(config, containment_ids, *, source_plugin, target_plugin,
            plasma_version, backup, manifest, expected_sha256=None,
            write=False, offline=False):
    """Plan by default; writes require offline acknowledgement and snapshot hash.

    Backup and manifest must be fresh paths beside config. Partial failures retain
    recovery artifacts and never overwrite them on retry. Locks are advisory:
    an offline, quiescent directory is required (not a live editor/session).
    """
    config, backup, manifest = map(_path, (config, backup, manifest))
    if len({config, backup, manifest}) != 3 or backup.parent != config.parent or manifest.parent != config.parent:
        raise MigrationError('Config, backup, manifest must be distinct sibling paths')
    ids = list(containment_ids)
    with _lock(config) as directory_fd:
        original, info = _read(config)
        transformed = transform_config(original, ids, source_plugin=source_plugin,
                                       target_plugin=target_plugin, plasma_version=plasma_version)
        before = sha256(original)
        if expected_sha256 is not None and expected_sha256 != before:
            raise MigrationError('Stale expected SHA-256')
        if backup.exists() or manifest.exists():
            raise MigrationError('Refusing preexisting backup or manifest')
        record = dict(schema_version=1, config=str(config), backup=str(backup),
                      containment_ids=ids, source_plugin=source_plugin,
                      target_plugin=target_plugin, plasma_version=plasma_version,
                      original_sha256=before, target_sha256=sha256(transformed))
        if write:
            if not offline or expected_sha256 is None:
                raise MigrationError('Writes require offline acknowledgement and expected SHA-256')
            assert_offline()
            _exclusive(backup, original)
            _exclusive(manifest, (json.dumps(record, indent=2) + '\n').encode())
            os.fsync(directory_fd)
            if _read(backup)[0] != original:
                raise MigrationError('Backup verification failed')
            _replace(config, original, info, transformed, directory_fd)
        return dict(record, written=write)


def rollback(config, *, manifest, write=False, offline=False):
    """Restore original bytes only when target and backup still match manifest."""
    config, manifest = map(_path, (config, manifest))
    with _lock(config) as directory_fd:
        record = json.loads(_read(manifest)[0])
        if record.get('schema_version') != 1 or record.get('config') != str(config):
            raise MigrationError('Unsupported manifest version or wrong target')
        backup = _path(record['backup'])
        if len({config, backup, manifest}) != 3 or backup.parent != config.parent or manifest.parent != config.parent:
            raise MigrationError('Invalid manifest paths')
        original, _ = _read(backup)
        current, info = _read(config)
        if sha256(original) != record['original_sha256'] or sha256(current) != record['target_sha256']:
            raise MigrationError('Backup or target checksum mismatch; refusing newer changes')
        expected = transform_config(original, record['containment_ids'],
                                    source_plugin=record['source_plugin'],
                                    target_plugin=record['target_plugin'],
                                    plasma_version=record['plasma_version'])
        if current != expected:
            raise MigrationError('Manifest does not describe a plugin-only migration')
        if write:
            if not offline:
                raise MigrationError('Writes require offline acknowledgement')
            assert_offline()
            _replace(config, current, info, original, directory_fd)
        return dict(record, written=write, rollback=True)

STOCK = 'org.kde.plasma.folder'
SECTOR = 'local.sector.desktop'
SUPPORTED_VERSION = '6.8.2'
SUPPORTED_VERSIONS = ('6.8.2', '6.8.3')


class MigrationError(ValueError):
    """Unsafe, unsupported, or stale migration request."""


def transform_config(data, containment_ids, *, source_plugin, target_plugin,
                     plasma_version=SUPPORTED_VERSION):
    """Replace only selected top-level desktop plugin value spans."""
    if plasma_version not in SUPPORTED_VERSIONS:
        raise MigrationError('Only Plasma 6.8.2/6.8.3 are supported')
    if {source_plugin, target_plugin} != {STOCK, SECTOR}:
        raise MigrationError('Source and target must be opposite allowed plugins')
    ids = list(containment_ids)
    if (not ids or any(not isinstance(i, str) or not re.fullmatch(r'[1-9][0-9]*', i) for i in ids)
            or len(set(ids)) != len(ids)):
        raise MigrationError('Explicit unique canonical containment IDs required')
    if not isinstance(data, bytes) or not data or b'\x00' in data:
        raise MigrationError('Expected nonempty config bytes without NUL')
    try:
        data.decode('utf-8')
    except UnicodeDecodeError as exc:
        raise MigrationError('Config must be UTF-8') from exc
    sections = {}
    section = None
    offset = 0
    for line in data.splitlines(keepends=True):
        body = line.removesuffix(b'\n').removesuffix(b'\r')
        if b'\r' in body or any(c < 32 and c != 9 for c in body):
            raise MigrationError('Unsupported control character')
        stripped = body.strip(b' \t')
        if not stripped or stripped.startswith((b'#', b';')):
            offset += len(line)
            continue
        if stripped.startswith(b'['):
            if not re.fullmatch(rb'(\[[^\[\]\\\r\n]+\])+', stripped):
                raise MigrationError('Malformed or escaped section')
            section = tuple(re.findall(rb'\[([^\]]+)\]', stripped))
            if any(part.startswith(b'$') for part in section) or section in sections:
                raise MigrationError('Unsupported section flags or duplicate section')
            if section[0] == b'Containments' and (len(section) < 2 or not re.fullmatch(rb'[1-9][0-9]*', section[1])):
                raise MigrationError('Malformed containment ID')
            sections[section] = {}
        else:
            match = re.fullmatch(rb'([ \t]*)([^=\[\]\\]+?)([ \t]*=[ \t]*)(.*?)([ \t]*)', body)
            if not match or section is None:
                raise MigrationError('Malformed key or unsupported key flags')
            key = match[2].strip(b' \t')
            if not key or key in sections[section]:
                raise MigrationError('Empty or duplicate key')
            sections[section][key] = (match[4], offset + match.start(4), offset + match.end(4))
        offset += len(line)
    replacements = []
    for ident in ids:
        fields = sections.get((b'Containments', ident.encode()), {})
        if fields.get(b'formfactor', (None,))[0] != b'0' or fields.get(b'location', (None,))[0] != b'0':
            raise MigrationError('Selected containment is not an explicit desktop')
        value, start, end = fields.get(b'plugin', (None, 0, 0))
        if value != source_plugin.encode():
            raise MigrationError('Selected plugin does not match expected source')
        replacements.append((start, end))
    for start, end in sorted(replacements, reverse=True):
        data = data[:start] + target_plugin.encode() + data[end:]
    return data


def transform(data: bytes, containment_ids: list[str], source=STOCK, target=SECTOR) -> bytes:
    """Pure pinned-format convenience API; reverse by swapping source/target."""
    return transform_config(data, containment_ids, source_plugin=source, target_plugin=target,
                            plasma_version=SUPPORTED_VERSION)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, epilog=(
        'Dry run is the default. For writes, log out of Plasma first and use an offline '
        'console; this tool never stops or starts a shell. Keep all editors closed. '
        'Review original_sha256 from dry run, then pass it with --expected-sha256. '
        'Backup and manifest are retained after rollback.'))
    commands = parser.add_subparsers(dest='command', required=True)
    for command in ('migrate', 'rollback'):
        sub = commands.add_parser(command)
        sub.add_argument('--config', required=True)
        sub.add_argument('--manifest', required=True)
        sub.add_argument('--write', action='store_true')
        sub.add_argument('--offline', action='store_true', help='Acknowledge offline, quiescent config')
        if command == 'migrate':
            sub.add_argument('--backup', required=True)
            sub.add_argument('--containment-id', dest='containment_ids', action='append', required=True)
            sub.add_argument('--source-plugin', required=True, choices=(STOCK, SECTOR))
            sub.add_argument('--target-plugin', required=True, choices=(STOCK, SECTOR))
            sub.add_argument('--plasma-version', required=True)
            sub.add_argument('--expected-sha256')
    options = vars(parser.parse_args(argv))
    command = options.pop('command')
    try:
        result = (migrate if command == 'migrate' else rollback)(**options)
    except (ValueError, OSError, KeyError, TypeError) as exc:
        parser.exit(2, f'Refused: {exc}\n')
    print(json.dumps(result, indent=2))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
