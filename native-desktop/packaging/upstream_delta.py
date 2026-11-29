#!/usr/bin/env python3
"""Export Sector's vendored-source changes against the pinned upstream commit.

Never compare against a maintenance branch's moving HEAD: that mixes upstream
patch releases into our own changes. Does not modify either source tree.
"""
import argparse
import difflib
import hashlib
import importlib.util
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path,
                        default=Path.home() / '.hermes/cache/scratch/sector-plasma-desktop')
    args = parser.parse_args()
    spec = importlib.util.spec_from_file_location('prepare_package', ROOT / 'packaging/prepare_package.py')
    package = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(package)
    origin = package.UPSTREAM
    commit = subprocess.check_output(['git', '-C', str(args.source), 'rev-parse', origin['tag'] + '^{commit}'], text=True).strip()
    if commit != origin['commit']:
        raise RuntimeError('Upstream tag does not match pinned commit')
    vendor = ROOT / 'vendor/plasma-desktop'
    changes, hashes, patches = [], {}, []
    for path in sorted(vendor.rglob('*')):
        if not path.is_file():
            continue
        relative = path.relative_to(vendor).as_posix()
        original = subprocess.run(['git', '-C', str(args.source), 'show', commit + ':' + relative],
                                  capture_output=True, check=True).stdout
        current = path.read_bytes()
        hashes[relative] = hashlib.sha256(current).hexdigest()
        if original == current:
            continue
        changes.append(relative)
        patches.extend(difflib.unified_diff(original.decode().splitlines(keepends=True),
                                          current.decode().splitlines(keepends=True),
                                          fromfile='a/' + relative, tofile='b/' + relative))
    evidence = ROOT / 'tests/evidence'
    evidence.mkdir(exist_ok=True)
    (evidence / 'upstream-v6.8.2.patch').write_text(''.join(patches))
    report = {'upstream': origin, 'compared_files': len(hashes),
              'changed_files': changes, 'vendor_sha256': hashes}
    (evidence / 'upstream-delta.json').write_text(json.dumps(report, indent=2) + '\n')
    print(f'Compared {len(hashes)} vendored files against {commit}')
    print('Modified upstream files:', len(changes))
    for name in changes:
        print(' ', name)
    print('Patch:', evidence / 'upstream-v6.8.2.patch')


if __name__ == '__main__':
    main()
