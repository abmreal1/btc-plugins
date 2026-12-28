// Which GitHub repository the downloads live in. Worked out from the address on github.io.
const [OWNER, REPO] = location.hostname.endsWith('.github.io')
  ? [location.hostname.split('.')[0], location.pathname.split('/')[1] || location.hostname]
  : ['abmreal1', 'btc-plugins'];
const GH = `https://github.com/${OWNER}/${REPO}`;
const slug = s => s.toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '');
const el = (tag, props = {}, ...kids) => { const e = Object.assign(document.createElement(tag), props); e.append(...kids); return e; };
const mb = n => n >= 1e6 ? `${Math.round(n / 1e6)} MB` : `${Math.max(1, Math.round(n / 1e3))} KB`;

// Names of the single-plugin installers that are up, or null while that isn't known.
let singles = null;
// Best Mac file and best Windows file out of everything uploaded to a release.
function pick(assets) {
  const by = re => assets.find(a => re.test(a.name));
  return { mac: by(/\.pkg$/i) || by(/\.dmg$/i) || by(/mac.*\.zip$/i), win: by(/\.exe$/i) || by(/\.msi$/i) || by(/win.*\.zip$/i) };
}
async function releases() {
  const r = await fetch(`https://api.github.com/repos/${OWNER}/${REPO}/releases?per_page=100`);
  if (!r.ok) throw new Error(r.status);
  const all = await r.json(); singles = new Set((all.find(x => x.tag_name === 'btc-connect-installers') || { assets: [] }).assets.map(a => a.name));
  const app = all.find(x => x.tag_name === 'btc-connect');
  if (window.cmac) connectButtons(app ? app.assets.map(a => a.name) : []);
  return all.filter(x => !x.draft && x.assets.length && !x.tag_name.startsWith('btc-connect'));
}
// Only offer the versions of BTC Connect that are up.
function connectButtons(names) {
  cmac.hidden = !names.includes('BTC-Connect-Mac.pkg'); cwin.hidden = !names.includes('BTC-Connect-Windows-Setup.exe');
  const late = [cmac.hidden && 'Mac', cwin.hidden && 'Windows'].filter(Boolean);
  if (late.length) cmac.parentNode.after(el('p', { textContent: `The ${late.join(' and ')} version${late.length > 1 ? 's are' : ' is'} on the way.` }));
}
