"""Download pinned Arduino archives, verify contents and produce complete project ZIP.
Python 3 standard library only. Run on the development computer, not the ESP32.
"""
import hashlib
import json
from pathlib import Path
import shutil
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parent
LIBDIR = ROOT / 'Library_ZIPs'


def validate(path, lib):
    with zipfile.ZipFile(path) as z:
        props = [n for n in z.namelist() if n.count('/') == 1 and n.endswith('/library.properties')]
        if len(props) != 1:
            raise ValueError(f'Unexpected library archive layout: {lib["file"]}')
        values = dict(line.split('=', 1) for line in z.read(props[0]).decode('utf-8-sig').splitlines() if '=' in line)
        if values.get('name') != lib['name'] or values.get('version') != lib['version']:
            raise ValueError(f'Library name/version mismatch: {lib["file"]}')
        if z.testzip() is not None:
            raise ValueError(f'Corrupted ZIP: {lib["file"]}')


def main():
    libs = json.loads((LIBDIR / 'versions.json').read_text(encoding='utf-8'))
    hashes = []
    for lib in libs:
        target = LIBDIR / lib['file']
        tmp = target.with_suffix('.zip.part')
        print(f'Downloading {lib["name"]} {lib["version"]}...', flush=True)
        try:
            with urllib.request.urlopen(lib['url'], timeout=120) as response, tmp.open('wb') as f:
                shutil.copyfileobj(response, f)
            validate(tmp, lib)
            tmp.replace(target)
        finally:
            tmp.unlink(missing_ok=True)
        hashes.append(f'{hashlib.sha256(target.read_bytes()).hexdigest()}  {target.name}')
    (LIBDIR / 'SHA256SUMS.txt').write_text('\n'.join(hashes) + '\n', encoding='ascii')
    out = ROOT.parent / 'PocketGPT_v2.11_With_All_Library_ZIPs.zip'
    tmp = out.with_suffix('.zip.part')
    try:
        with zipfile.ZipFile(tmp, 'w', zipfile.ZIP_DEFLATED) as z:
            for p in sorted(ROOT.rglob('*')):
                if p.is_file() and '__pycache__' not in p.parts and not p.name.endswith('.part'):
                    z.write(p, p.relative_to(ROOT.parent))
        tmp.replace(out)
    finally:
        tmp.unlink(missing_ok=True)
    print(f'Complete archive: {out}')


if __name__ == '__main__':
    main()
