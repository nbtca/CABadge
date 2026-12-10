"""Refresh app-snapshot size and SHA-256 fields without changing source provenance."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

from check_contracts import ROOT, tree_path


def snapshot_manifests(root):
    return sorted((root / 'apps').glob('*/MANIFEST.json'))


def refresh(root, manifest, staged=False):
    data = json.loads(manifest.read_text(encoding='utf-8'))
    changed = False
    for item in data['files']:
        target = tree_path(manifest.parent, item['path'])
        if staged:
            path = target.relative_to(root).as_posix()
            raw = subprocess.check_output(['git', 'show', ':' + path], cwd=root)
        else:
            raw = target.read_bytes()
        digest = hashlib.sha256(raw).hexdigest()
        if (item['bytes'], item['sha256']) != (len(raw), digest):
            changed = True
            item['bytes'], item['sha256'] = len(raw), digest
    return data if changed else None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--write', action='store_true', help='Update digest/size entries; default reports drift')
    parser.add_argument('--staged', action='store_true', help='Read file bytes from the Git index; useful with staged line-ending normalization')
    args = parser.parse_args()
    updates = []
    try:
        for p in snapshot_manifests(ROOT):
            result = refresh(ROOT, p, args.staged)
            if result is not None:
                updates.append((p, result))
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f'Snapshot manifest check failed: {exc}\n')
    for p, data in updates:
        print(p.relative_to(ROOT).as_posix())
        if args.write:
            p.write_text(json.dumps(data, ensure_ascii=False, indent=2) + '\n', encoding='utf-8', newline='\n')
    if updates and not args.write:
        parser.exit(1, 'Snapshot manifest digests differ; review changed app files, then run with --write.\n')
    print(f'PASS: app snapshot manifests ({"updated" if args.write else "drift"}: {len(updates)}).')


if __name__ == '__main__':
    main()
