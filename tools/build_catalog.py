#!/usr/bin/env python3
"""Builds catalog.json, the list that BTC Connect and the website read. Runs on macOS in GitHub Actions.

Every published release is opened up. Each plugin or app inside is packed into its own
zip in the "btc-connect-files" release, so people can download them one at a time.
If a name is in more than one release, the newest release wins.
"""
import glob, hashlib, json, os, plistlib, re, shutil, subprocess, sys, tempfile, urllib.parse
from pathlib import Path

REPO = os.environ.get('GH_REPO', 'abmreal1/btc-plugins')
FILES_TAG, APP_TAG = 'btc-connect-files', 'btc-connect'
SITE = 'https://abmreal1.github.io/btc-plugins/'
ROOT = Path(__file__).resolve().parent.parent
FOLDERS = {'.vst3': 'VST3', '.component': 'Components', '.app': 'Applications'}

def sh(*a, **k): return subprocess.run([str(x) for x in a], check=True, text=True, stdout=subprocess.PIPE, **k).stdout
def api(path): return json.loads(sh('gh', 'api', f'repos/{REPO}/{path}'))
def slug(s): return re.sub(r'[^a-z0-9]+', '-', s.lower()).strip('-')
def warn(m): print(f'::warning::{m}')

def file_sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''): h.update(b)
    return h.hexdigest()

def tree_sha(folder):
    """Fingerprint of a bundle. core.rs must work it out the same way."""
    rows = []
    for d, _, names in os.walk(folder):
        for n in names:
            p = os.path.join(d, n)
            if n == '.DS_Store' or os.path.islink(p): continue
            rows.append((os.path.relpath(p, folder).replace(os.sep, '/').encode(), file_sha(p)))
    h = hashlib.sha256()
    for rel, s in sorted(rows): h.update(rel + b'\0' + s.encode() + b'\n')
    return h.hexdigest()

def bundles(folder):
    """Outermost plugin and app bundles under a folder."""
    out = []
    for d, dirs, _ in os.walk(folder):
        for n in sorted(dirs):
            if os.path.splitext(n)[1] in FOLDERS and not os.path.islink(os.path.join(d, n)): out.append(Path(d, n))
        dirs[:] = [n for n in dirs if os.path.splitext(n)[1] not in FOLDERS and n != '__MACOSX']
    return out

def expand(asset, into):
    """Unpacks a .pkg, .dmg or .zip, including one packed inside another."""
    name = str(asset).lower()
    if name.endswith('.pkg'):
        sh('pkgutil', '--expand-full', asset, into)
    elif name.endswith('.dmg'):
        mnt = tempfile.mkdtemp()
        sh('hdiutil', 'attach', '-nobrowse', '-readonly', '-mountpoint', mnt, asset, input='Y\n')
        try: shutil.copytree(mnt, into, symlinks=True, ignore=shutil.ignore_patterns('Applications', '.*'))
        finally: subprocess.run(['hdiutil', 'detach', '-force', mnt])
    else:
        sh('ditto', '-x', '-k', asset, into)
    if not bundles(into):
        for inner in [p for e in ('pkg', 'dmg') for p in glob.glob(f'{into}/**/*.{e}', recursive=True) if os.path.isfile(p)]:
            expand(inner, f'{inner}.open')

def mac_info(b):
    with open(b / 'Contents/Info.plist', 'rb') as f: p = plistlib.load(f)
    exe = b / 'Contents/MacOS' / p.get('CFBundleExecutable', b.stem)
    return str(p.get('CFBundleShortVersionString') or p.get('CFBundleVersion') or ''), sh('lipo', '-archs', exe).split()

def pack(name, system, found, work, have):
    """Zips one plugin's bundles for one system. The file name carries the content, so files never change."""
    files, version, arch = [], '', None
    for b in found:
        row = {'folder': FOLDERS[b.suffix], 'name': b.name, 'tree': tree_sha(b)}
        if system == 'mac':
            v, a = mac_info(b); version = v or version
            arch = a if arch is None else [x for x in arch if x in a]
        files.append(row)
    files.sort(key=lambda f: (f['folder'], f['name']))
    key = hashlib.sha256(''.join(f['folder'] + f['name'] + f['tree'] for f in files).encode()).hexdigest()[:12]
    asset = f'{slug(name)}-{system}-{key}.zip'
    if asset in have:
        size, sha = have[asset]
    else:
        stage = Path(tempfile.mkdtemp(dir=work))
        for b in found:
            dest = stage / FOLDERS[b.suffix]; dest.mkdir(exist_ok=True)
            sh('ditto', '--noextattr', b, dest / b.name)
        out = work / asset
        sh('ditto', '-c', '-k', '--norsrc', stage, out)
        size, sha = out.stat().st_size, file_sha(out)
        sh('gh', 'release', 'upload', FILES_TAG, out, '--clobber', '-R', REPO)
        have[asset] = (size, sha)
    part = {'url': f'https://github.com/{REPO}/releases/download/{FILES_TAG}/{asset}', 'size': size, 'sha256': sha, 'files': files}
    if arch is not None: part['arch'] = arch
    return part, version

def paragraphs(body):
    text = re.sub(r'<[^>]*>|!\[[^\]]*\]\([^)]*\)', '', body or '').replace('\r', '')
    return [p.strip() for p in re.split(r'\n\s*\n', text) if p.strip()]

def picture(item, rel, only, work):
    """A picture on the site, an image attached to the release, or one pasted into its description."""
    for p in (ROOT / 'img').glob('*'):
        if slug(p.stem) == item['id']: return SITE + 'img/' + urllib.parse.quote(p.name)
    pics = [a for a in rel['assets'] if re.search(r'\.(png|jpe?g|webp)$', a['name'], re.I)]
    hit = next((a for a in pics if slug(Path(a['name']).stem) == item['id']), pics[0] if only and pics else None)
    if hit:
        dest = ROOT / 'img' / (re.sub(r'[^A-Za-z0-9]+', '-', item['name']).strip('-') + Path(hit['name']).suffix.lower())
        sh('gh', 'release', 'download', rel['tag_name'], '-R', REPO, '-p', hit['name'], '-O', dest, '--clobber')
        return SITE + 'img/' + dest.name
    pasted = re.search(r'https://github\.com/user-attachments/assets/[\w-]+', rel['body'] or '')
    return pasted[0] if only and pasted else None

def main():
    work = Path(tempfile.mkdtemp())
    if subprocess.run(['gh', 'release', 'view', FILES_TAG, '-R', REPO], capture_output=True).returncode:
        sh('gh', 'release', 'create', FILES_TAG, '-R', REPO, '--prerelease', '--latest=false', '-t', 'BTC Connect files',
           '-n', 'Made automatically. BTC Connect downloads single plugins from here. To add a plugin, publish a new release instead.')
    files_rel = api(f'releases/tags/{FILES_TAG}')
    stored = json.loads('[' + ','.join(sh('gh', 'api', '--paginate', f"repos/{REPO}/releases/{files_rel['id']}/assets?per_page=100", '--jq', '.[]').split('\n')[:-1]) + ']')
    have = {a['name']: (a['size'], a['digest'].split(':')[1]) for a in stored if (a.get('digest') or '').startswith('sha256:')}
    about = json.loads((ROOT / 'descriptions.json').read_text())
    old_path = ROOT / 'catalog.json'
    old = json.loads(old_path.read_text()) if old_path.exists() else {'items': []}

    rels = api('releases?per_page=100')
    app_rel = next((r for r in rels if r['tag_name'] == APP_TAG and not r['draft']), None)
    rels = sorted((r for r in rels if not r['draft'] and r['tag_name'] not in (FILES_TAG, APP_TAG)), key=lambda r: r['published_at'])
    items = {}
    for r in rels:
        names = {a['name'].lower(): a for a in r['assets']}
        def first(*res): return next((a for x in res for n, a in names.items() if re.search(x, n) and 'source' not in n), None)
        picks = {'mac': first(r'\.pkg$', r'\.dmg$', r'mac.*\.zip$'), 'win': first(r'win.*\.zip$')}
        setup = first(r'\.exe$', r'\.msi$')
        groups = {}
        for system, a in picks.items():
            if not a: continue
            box = work / r['tag_name'] / system; box.mkdir(parents=True)
            sh('gh', 'release', 'download', r['tag_name'], '-R', REPO, '-p', a['name'], '-D', box)
            try: expand(box / a['name'], box / 'open')
            except subprocess.CalledProcessError as e: warn(f"Could not open {a['name']}: {e}"); continue
            found = bundles(box / 'open')
            if system == 'win': found = [b for b in found if b.suffix == '.vst3' and (b / 'Contents/x86_64-win').is_dir()]
            if system == 'mac' and glob.glob(f"{box / 'open'}/**/Scripts", recursive=True):
                warn(f"{a['name']} has install scripts. BTC Connect copies the plugins but does not run scripts.")
            if not found: warn(f"No plugins or apps found in {a['name']}")
            for b in found: groups.setdefault(slug(b.stem), {'name': b.stem}).setdefault(system, []).append(b)
        # A Windows app is a plain installer, with no VST3 folder to take apart.
        if setup and not any('win' in g for g in groups.values()):
            only_app = [g for g in groups.values() if all(b.suffix == '.app' for b in g.get('mac', []))]
            name = r['name'] or r['tag_name']
            g = only_app[0] if len(only_app) == 1 and len(groups) == 1 else (groups.setdefault(slug(name), {'name': name}) if not groups else None)
            if g is not None: g['setup'] = setup
            else: warn(f"{setup['name']} could not be matched to one app")
        lines = dict(re.findall(r'^[-*\s]*\**([^:\n*]{2,60}?)\**\s*:\s*(.+)$', (r['body'] or '').replace('\r', ''), re.M))
        lines = {slug(k): v.strip() for k, v in lines.items()}
        intro = next(iter(paragraphs(r['body'])), '')
        for ident, g in groups.items():
            only = len(groups) == 1
            prev = items.get(ident, {})
            is_app = 'setup' in g or all(b.suffix == '.app' for b in g.get('mac', []) + g.get('win', []))
            it = {'id': ident, 'name': g['name'], 'kind': 'app' if is_app else 'plugin',
                  'about': about.get(g['name']) or lines.get(ident) or (intro if only else '') or prev.get('about', ''),
                  'added': prev.get('added', r['published_at']), 'updated': r['published_at'], 'release': r['tag_name'],
                  'version': prev.get('version', '')}
            it['picture'] = picture(it, r, only, work) or prev.get('picture')
            for system in ('mac', 'win'):
                if system in g:
                    it[system], v = pack(g['name'], system, g[system], work, have)
                    if v: it['version'] = v
                elif prev.get(system): it[system] = prev[system]
            if 'setup' in g:
                s = g['setup']
                it['win'] = {'url': s['browser_download_url'], 'size': s['size'], 'sha256': (s.get('digest') or ':').split(':')[1], 'installer': s['name'], 'files': []}
            items[ident] = it
    cat = {'items': sorted(items.values(), key=lambda i: i['name'].lower())}
    if app_rel:
        cat['app'] = {'version': (re.search(r'\d+(\.\d+)+', app_rel['name'] or '') or [''])[0]}
    if rels and not items: sys.exit('Releases exist but nothing was found in them. Keeping the old list.')
    old_path.write_text(json.dumps(cat, indent=1, ensure_ascii=False) + '\n')

    # Clear out files that neither this list nor the one before it uses.
    used = {i[s]['url'].rsplit('/', 1)[1] for c in (cat, old) for i in c['items'] for s in ('mac', 'win') if i.get(s)}
    for a in stored:
        if a['name'] not in used: sh('gh', 'release', 'delete-asset', FILES_TAG, a['name'], '-y', '-R', REPO)
    print(f"{len(items)} in the list:", ', '.join(i['name'] for i in cat['items']))

if __name__ == '__main__': main()
