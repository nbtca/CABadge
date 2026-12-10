"""Offline contracts for selected source mirrors and firmware version metadata."""
import json
from pathlib import Path, PurePosixPath
import re

ROOT = Path(__file__).resolve().parents[2]
CONTRACTS = 'tools/repository/snapshot_contracts.json'
VERSION = 'firmware-v7/version.json'
RELEASE_TAG = re.compile(r'v(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)(?:-[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?')
FIRMWARE_VERSION = re.compile(r'\d+\.\d+\.\d+(?:-[0-9A-Za-z][0-9A-Za-z_-]*)?')


def read_json(path):
    return json.loads(path.read_text(encoding='utf-8'))


def tree_path(root, value):
    path = PurePosixPath(value)
    if not path.parts or path.is_absolute() or '..' in path.parts or '\\' in value or ':' in value:
        raise ValueError(f'Invalid repository path: {value!r}')
    target = root.joinpath(*path.parts)
    if not target.resolve().is_relative_to(root.resolve()):
        raise ValueError(f'Path escapes the repository: {value!r}')
    return target


def snapshot_errors(root, contract):
    if contract.get('schema') != 1:
        raise ValueError('Unknown snapshot contract schema')
    apps = tree_path(root, contract['snapshot_root'])
    firmware = tree_path(root, contract['production_root'])
    declared = contract.get('portable_snapshot_examples', {})
    errors = []
    seen = set()
    for app, sources in contract['mirrors'].items():
        for rel in sources:
            pair = (app, rel)
            left = tree_path(apps, app + '/' + rel)
            right = tree_path(firmware, rel)
            label = f'{left.relative_to(root).as_posix()} vs {right.relative_to(root).as_posix()}'
            if pair in seen or rel in declared.get(app, {}):
                errors.append(f'Conflicting mirror declaration: {label}')
                continue
            seen.add(pair)
            if not left.is_file() or not right.is_file():
                errors.append(f'Missing mirror file: {label}')
            elif left.read_bytes() != right.read_bytes():
                errors.append(f'Byte-for-byte mirror differs: {label}')
    for app, sources in declared.items():
        for rel, reason in sources.items():
            if not isinstance(reason, str) or not reason.strip():
                errors.append(f'Missing portable snapshot rationale: {app}/{rel}')
            if not tree_path(apps, app + '/' + rel).is_file() or not tree_path(firmware, rel).is_file():
                errors.append(f'Missing portable snapshot example: {app}/{rel}')
    if not seen:
        errors.append('Snapshot mirror list is empty')
    return errors


def version_errors(config):
    version = config.get('version')
    ref = config.get('reference_release')
    errors = []
    if not isinstance(version, str) or len(version) > 31 or FIRMWARE_VERSION.fullmatch(version) is None:
        errors.append('Invalid embedded firmware version or ESP-IDF field length')
    if ref is not None:
        if not isinstance(ref, dict):
            return errors + ['reference_release must be an object or null']
        tag = ref.get('tag')
        if not isinstance(tag, str) or RELEASE_TAG.fullmatch(tag) is None:
            errors.append('Invalid reference release tag')
        binary_version = ref.get('firmware_version')
        if (not isinstance(binary_version, str) or len(binary_version) > 31
                or FIRMWARE_VERSION.fullmatch(binary_version) is None):
            errors.append('Invalid firmware version recorded for the reference release')
        if not isinstance(ref.get('tag_source_matches_firmware'), bool):
            errors.append('Reference release must explicitly state whether the tag source matches the attached firmware')
    if 'reference_release' not in config:
        errors.append('Declare reference_release explicitly (null is allowed for unpublished versions)')
    return errors


def main():
    try:
        errors = snapshot_errors(ROOT, read_json(ROOT / CONTRACTS))
        errors.extend(version_errors(read_json(ROOT / VERSION)))
    except (OSError, TypeError, ValueError, KeyError) as exc:
        raise SystemExit(f'Contract check failed: {exc}') from None
    if errors:
        raise SystemExit('\n'.join(errors))
    print('PASS: tracked source mirrors and firmware/release version metadata.')


if __name__ == '__main__':
    main()
