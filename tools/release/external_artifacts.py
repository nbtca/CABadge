"""Verify the canonical GitHub Release hardware ZIPs, without changing the checkout."""
from pathlib import Path
import hashlib
import io
import json
import re
import shutil
import tempfile
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[2]
CATALOG = Path(__file__).with_name('external_artifacts.json')
CAD_NAMES = {'cad/CABadge_V11_V2_1-STEP.zip', 'cad/CABadge_V11_V2_1-SolidWorks.zip'}
FABRICATION_NAMES = {
    'JXBadge_EVT_20260909_c7c59dff_PCB.zip',
    'JXBadge_EVT_20260909_c7c59dff_TOP_STENCIL.zip',
}


def read_catalog():
    return json.loads(CATALOG.read_text(encoding='utf-8'))


def check_bytes(raw, spec):
    if len(raw) != spec['bytes'] or hashlib.sha256(raw).hexdigest() != spec['sha256']:
        raise ValueError(f'Size/SHA-256 mismatch: {spec.get("path", spec.get("url"))}')


class HttpsRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        if not newurl.startswith('https://'):
            raise ValueError('Release download attempted an insecure redirect')
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def download(spec):
    url = spec['url']
    if not re.fullmatch(r'https://github\.com/nbtca/CABadge/releases/download/[\w.-]+/[\w.-]+\.zip', url):
        raise ValueError(f'Unexpected release download URL: {url}')
    if not 0 < spec['bytes'] <= 80 * 1024 * 1024:
        raise ValueError(f'Unexpected release download size: {url}')
    req = urllib.request.Request(url, headers={'User-Agent': 'CABadge-artifact-verification/1'})
    with urllib.request.build_opener(HttpsRedirect()).open(req, timeout=120) as response:
        raw = response.read(spec['bytes'] + 1)
    check_bytes(raw, spec)
    return raw


def hydrate_enclosure(directory, work_dir, *, fetch=download, catalog=None):
    """Copy the checkout snapshot, add the exact release ZIPs, and verify the full payload."""
    import prepare

    catalog = read_catalog() if catalog is None else catalog
    directory = Path(directory)
    if prepare.read_json(directory / 'MANIFEST.json').get('cad_published_separately') is not True:
        raise ValueError('Enclosure checkout does not use separately published CAD')
    prepare.verify_enclosure(directory)
    specs = catalog['enclosure_downloads']
    if len(specs) != len(CAD_NAMES) or {item['path'] for item in specs} != CAD_NAMES:
        raise ValueError('Canonical enclosure CAD paths do not match the release contract')
    staged = Path(work_dir) / directory.name
    shutil.copytree(directory, staged)
    for spec in specs:
        raw = fetch(spec)
        check_bytes(raw, spec)
        (staged / spec['path']).write_bytes(raw)
    mpath = staged / 'MANIFEST.json'
    m = prepare.read_json(mpath)
    del m['cad_published_separately']
    mpath.write_text(json.dumps(m, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    prepare.refresh_manifest(staged)
    return staged


def verify_fabrication(spec, *, fetch=download):
    members = spec['members']
    if len(members) != len(FABRICATION_NAMES) or {item['path'] for item in members} != FABRICATION_NAMES:
        raise ValueError('Canonical fabrication paths do not match the release contract')
    raw = fetch(spec)
    check_bytes(raw, spec)
    seen = set()
    with zipfile.ZipFile(io.BytesIO(raw)) as archive:
        for item in members:
            name = item['path']
            if name in seen or archive.namelist().count(name) != 1:
                raise ValueError(f'Expected exactly one pinned fabrication member: {name}')
            seen.add(name)
            with archive.open(name) as nested:
                raw = nested.read(item['bytes'] + 1)
            check_bytes(raw, item)
            with zipfile.ZipFile(io.BytesIO(raw)) as inner:
                if inner.testzip() is not None:
                    raise ValueError(f'Invalid fabrication ZIP: {name}')
    return sorted(seen)


def main():
    import prepare

    catalog = read_catalog()
    try:
        with tempfile.TemporaryDirectory(prefix='cabadge-assets-') as work:
            staged = hydrate_enclosure(ROOT / catalog['enclosure_directory'], work, catalog=catalog)
            result = prepare.verify_enclosure(staged)
        members = verify_fabrication(catalog['fabrication_download'])
    except (OSError, ValueError, KeyError, zipfile.BadZipFile) as exc:
        raise SystemExit(f'Published hardware artifact check failed: {exc}') from exc
    print(json.dumps({'enclosure': result, 'fabrication_members': members}, ensure_ascii=False))


if __name__ == '__main__':
    main()
