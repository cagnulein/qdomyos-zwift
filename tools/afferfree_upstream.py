#!/usr/bin/env python3
"""Reproducible, reviewed AfferFree imports. Never execute upstream build scripts."""
import argparse
import difflib
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
LOCK = Path('tools/afferfree/upstream.json')
LICENSES = ['licenses/AfferFree-MIT.txt', 'src/android/assets/licenses/AfferFree.txt']


def digest(value):
    return hashlib.sha256(value).hexdigest()


def revision(upstream):
    value = subprocess.check_output(['git', '-C', str(upstream), 'rev-parse', 'HEAD'], text=True).strip()
    if len(value) != 40 or any(c not in '0123456789abcdef' for c in value):
        raise ValueError('Expected a complete upstream Git commit')
    return value


def header(commit):
    return ('// SPDX-License-Identifier: MIT\n// Copyright (c) 2026 Anthony Doud\n'
            '// Adapted from AfferFree ' + commit + '; see assets/licenses/AfferFree.txt.\n').encode()


def verify(root):
    lock = json.loads((root / LOCK).read_text())
    for entry in lock['files']:
        if digest((root / entry['path']).read_bytes()) != entry['sha256']:
            raise ValueError('Unrecorded vendor change: ' + entry['path'])
        if digest((root / entry['patch']).read_bytes()) != entry['patch_sha256']:
            raise ValueError('Unrecorded downstream patch change: ' + entry['patch'])
    for path in LICENSES:
        if digest((root / path).read_bytes()) != lock['license_sha256']:
            raise ValueError('Changed or incomplete MIT license: ' + path)
    return lock


def mit_body(value):
    # Allow a future upstream copyright year/author update while retaining MIT terms in full.
    return '\n'.join(line for line in value.decode().splitlines() if not line.startswith('Copyright '))


def update(root, upstream):
    lock = verify(root)
    commit = revision(upstream)
    license_text = (upstream / 'LICENSE').read_bytes()
    if mit_body(license_text) != mit_body((root / LICENSES[0]).read_bytes()):
        raise ValueError('Upstream license terms changed; explicit license review required')
    prepared = {}
    with tempfile.TemporaryDirectory(prefix='qz-afferfree-') as name:
        stage = Path(name)
        for entry in lock['files']:
            original = (upstream / entry['upstream_path']).read_bytes()
            destination = stage / entry['path']
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.write_bytes(original)
            patch = root / entry['patch']
            if patch.stat().st_size:
                result = subprocess.run(['git', 'apply', '--check', str(patch)], cwd=stage, capture_output=True, text=True)
                if result.returncode:
                    raise ValueError('Upstream changed an adapted file; review ' + entry['path'] + ': ' + result.stderr)
                subprocess.run(['git', 'apply', str(patch)], cwd=stage, check=True, capture_output=True)
            content = header(commit) + destination.read_bytes()
            prepared[entry['path']] = content
            entry['upstream_sha256'] = digest(original)
            entry['sha256'] = digest(content)
    # Validate all patches and the license before replacing any tracked source file.
    for path, content in prepared.items():
        (root / path).write_bytes(content)
    for path in LICENSES:
        (root / path).write_bytes(license_text)
    lock['commit'] = commit
    lock['license_sha256'] = digest(license_text)
    (root / LOCK).write_text(json.dumps(lock, indent=2) + '\n')
    print('AfferFree sources synchronized at ' + commit)
    return lock


def record(root, upstream):
    lock = json.loads((root / LOCK).read_text())
    commit = revision(upstream)
    if commit != lock['commit']:
        raise ValueError('Record downstream patches only against the locked upstream revision')
    for entry in lock['files']:
        original = (upstream / entry['upstream_path']).read_bytes()
        current = (root / entry['path']).read_bytes()
        prefix = header(commit)
        if not current.startswith(prefix):
            raise ValueError('Missing MIT/provenance header: ' + entry['path'])
        patch = ''.join(difflib.unified_diff(original.decode().splitlines(True),
                         current[len(prefix):].decode().splitlines(True),
                         fromfile='a/' + entry['path'], tofile='b/' + entry['path']))
        (root / entry['patch']).write_text(patch)
        entry['patch_sha256'] = digest(patch.encode())
        entry['upstream_sha256'] = digest(original)
        entry['sha256'] = digest(current)
    lock['license_sha256'] = digest((upstream / 'LICENSE').read_bytes())
    (root / LOCK).write_text(json.dumps(lock, indent=2) + '\n')
    verify(root)
    print('Downstream adaptations and full MIT license recorded')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=['check', 'check-upstream', 'update', 'record'])
    parser.add_argument('--upstream', type=Path)
    args = parser.parse_args()
    try:
        if args.command == 'check':
            lock = verify(ROOT)
            print('Vendor sources, patches and MIT license match ' + lock['commit'])
        else:
            if args.upstream is None:
                parser.error('--upstream is required')
            upstream = args.upstream.resolve()
            if args.command == 'record':
                record(ROOT, upstream)
            elif args.command == 'update':
                update(ROOT, upstream)
            else:
                lock = verify(ROOT)
                if revision(upstream) != lock['commit']:
                    raise ValueError('New AfferFree upstream commit: ' + revision(upstream))
                print('AfferFree is current at ' + lock['commit'])
    except (ValueError, OSError, subprocess.SubprocessError) as error:
        parser.exit(1, str(error) + '\n')


if __name__ == '__main__':
    main()
