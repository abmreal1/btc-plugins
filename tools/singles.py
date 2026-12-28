#!/usr/bin/env python3
"""Makes one installer for each plugin in catalog.json, for the site's Download buttons. Runs in GitHub Actions, on the system it builds for.

    python3 tools/singles.py mac|win

Plugins that already have a release of their own are left alone. Only plugins that changed are built again. Every installer is
installed and checked before it goes up.
"""
import hashlib, json, os, plistlib, re, shutil, subprocess, sys, tempfile, urllib.request
from pathlib import Path
from xml.sax.saxutils import escape

REPO, TAG, SYSTEM = os.environ.get('GH_REPO', 'abmreal1/btc-plugins'), 'btc-connect-installers', sys.argv[1]
ROOT = Path(__file__).resolve().parent.parent
MAC = {'VST3': 'Library/Audio/Plug-Ins/VST3', 'Components': 'Library/Audio/Plug-Ins/Components', 'Applications': 'Applications'}

def run(*a, **k): return subprocess.run([str(x) for x in a], check=True, **k)

def tree(folder):
    """What is in a folder, as names and fingerprints."""
    return {p.relative_to(folder).as_posix(): (os.readlink(p) if p.is_symlink() else hashlib.sha256(p.read_bytes()).hexdigest()) for p in Path(folder).rglob('*') if p.is_symlink() or p.is_file()}

def mac(item, box, out):
    root = box / 'root'
    for sub in box.joinpath('x').iterdir():
        (root / MAC[sub.name]).parent.mkdir(parents=True, exist_ok=True); run('ditto', sub, root / MAC[sub.name])
    found = [p for d in MAC.values() if (root / d).is_dir() for p in (root / d).iterdir()]
    for p in found: run('codesign', '--verify', '--deep', '--strict', p)
    plist = box / 'parts.plist'; run('pkgbuild', '--analyze', '--root', root, plist, stdout=subprocess.DEVNULL)
    parts = plistlib.loads(plist.read_bytes())
    for p in parts:
        if 'BundleIsRelocatable' in p: p['BundleIsRelocatable'] = False
    plist.write_bytes(plistlib.dumps(parts))
    ident = f"ai.vyno.single.{item['id']}"
    run('pkgbuild', '--root', root, '--component-plist', plist, '--identifier', ident, '--version', item.get('version') or '1.0', '--install-location', '/', box / 'one.pkg', stdout=subprocess.DEVNULL)
    chips = ','.join(item['mac'].get('arch') or ['arm64', 'x86_64'])
    (box / 'd.xml').write_text(f'''<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2"><title>{escape(item['name'])}</title><options customize="never" require-scripts="false" hostArchitectures="{chips}"/>
<domains enable_anywhere="false" enable_currentUserHome="false" enable_localSystem="true"/><volume-check><allowed-os-versions><os-version min="11.0"/></allowed-os-versions></volume-check>
<choices-outline><line choice="all"/></choices-outline><choice id="all" title="{escape(item['name'])}"><pkg-ref id="{ident}"/></choice><pkg-ref id="{ident}">one.pkg</pkg-ref></installer-gui-script>''')
    run('productbuild', '--distribution', box / 'd.xml', '--package-path', box, out, stdout=subprocess.DEVNULL)
    run('sudo', 'installer', '-pkg', out, '-target', '/', stdout=subprocess.DEVNULL)
    for p in found:
        there = Path('/') / p.relative_to(root)
        if tree(there) != tree(p): sys.exit(f'{there} was not installed properly')
        run('codesign', '--verify', '--deep', '--strict', there)

def win(item, box, out):
    vst, name = box / 'x' / 'VST3', item['name']
    iscc = Path(os.environ['ProgramFiles(x86)']) / 'Inno Setup 6' / 'ISCC.exe'
    if not iscc.exists(): run('choco', 'install', 'innosetup', '-y', '--no-progress', shell=True, stdout=subprocess.DEVNULL)
    files = '\n'.join(f'Source: "{p}\\*"; DestDir: "{{commoncf64}}\\VST3\\{p.name}"; Flags: recursesubdirs ignoreversion' for p in vst.iterdir())
    (box / 's.iss').write_text(f'''[Setup]
AppId=BTC-Single-{item['id']}
AppName={name}
AppVersion={item.get('version') or '1.0'}
AppPublisher=BTC Studio
DefaultDirName={{autopf}}\\BTC Plugins\\{name}
DisableDirPage=yes
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
OutputDir={out.parent}
OutputBaseFilename={out.stem}
[Files]
{files}
''', encoding='utf-8-sig')
    run(iscc, '/Qp', box / 's.iss', stdout=subprocess.DEVNULL)
    run(out, '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART')
    for p in vst.iterdir():
        there = Path(os.environ['CommonProgramFiles']) / 'VST3' / p.name
        if tree(there) != tree(p): sys.exit(f'{there} was not installed properly')

def main():
    items = json.loads((ROOT / 'catalog.json').read_text(encoding='utf-8'))['items']
    work = Path(tempfile.mkdtemp()); record = work / f'made-{SYSTEM}.json'; done = {}
    if subprocess.run(['gh', 'release', 'download', TAG, '-R', REPO, '-p', record.name, '-D', str(work)], capture_output=True).returncode == 0: done = json.loads(record.read_text())
    end = '-Mac.pkg' if SYSTEM == 'mac' else '-Windows-Setup.exe'; made = 0
    for item in items:
        part = item.get(SYSTEM)
        if not part or part.get('installer') or item['release'] == item['id'] or done.get(item['id']) == part['sha256']: continue
        box = work / item['id']; box.mkdir(); pack = box / 'p.zip'; urllib.request.urlretrieve(part['url'], pack)
        if hashlib.sha256(pack.read_bytes()).hexdigest() != part['sha256']: sys.exit(f"{item['name']}: the download doesn't match the list")
        if SYSTEM == 'mac': run('ditto', '-x', '-k', pack, box / 'x')
        else: shutil.unpack_archive(pack, box / 'x')
        out = work / 'out' / (re.sub(r'[^A-Za-z0-9]+', '-', item['name']) + end); out.parent.mkdir(exist_ok=True)
        (mac if SYSTEM == 'mac' else win)(item, box, out)
        run('gh', 'release', 'upload', TAG, out, '--clobber', '-R', REPO); done[item['id']] = part['sha256']; made += 1
        record.write_text(json.dumps(done, indent=1)); run('gh', 'release', 'upload', TAG, record, '--clobber', '-R', REPO)
        print(f"{item['name']}: {out.name}, {out.stat().st_size / 1e6:.1f} MB, installs", flush=True); shutil.rmtree(box, ignore_errors=True)
    print(f'{made} made, {len(done)} up in total')

if __name__ == '__main__': main()
