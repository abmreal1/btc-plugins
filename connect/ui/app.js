const { invoke } = window.__TAURI__.core, { listen } = window.__TAURI__.event;
const $ = id => document.getElementById(id);
const el = (tag, props = {}, ...kids) => { const e = Object.assign(document.createElement(tag), props); e.append(...kids.filter(Boolean)); return e; };
const count = (n, w) => `${n} ${w}${n === 1 ? '' : 's'}`;
let items = [], status = {}, system = 'mac', tab = 'All', going = {}, version = '';

const wants = s => s === 'none' || s === 'update';
const mb = n => n >= 1e6 ? `${Math.round(n / 1e6)} MB` : `${Math.max(1, Math.round(n / 1e3))} KB`;
const isNew = i => status[i.id] === 'none' && Date.now() - Date.parse(i.added) < 14 * 864e5 && items.some(x => Date.parse(i.added) - Date.parse(x.added) > 36e5);

function note(text, action, run) {
  $('note').hidden = !text; $('note').replaceChildren(text || '');
  if (action) $('note').append(el('button', { textContent: action, onclick: run }));
}
function card(i) {
  const s = status[i.id], g = going[i.id], part = i[system];
  const pic = el('div', { className: 'pic' }), letter = () => el('span', { textContent: i.name[0] });
  if (i.picture) { const im = el('img', { src: i.picture, alt: '', loading: 'lazy' }); im.onerror = () => pic.replaceChildren(letter()); pic.append(im); } else pic.append(letter());
  const row = el('div', { className: 'do' });
  if (g) {
    const b = el('button', { className: 'btn going', disabled: true }, el('i'), el('b', { textContent: g.text }));
    b.style.setProperty('--p', g.percent / 100); row.append(b);
  } else if (s === 'missing') row.append(el('span', { className: 'off', textContent: system === 'mac' ? 'Windows only' : 'Mac only' }));
  else if (s === 'chip') row.append(el('span', { className: 'off', textContent: 'Needs a Mac with Apple Silicon' }));
  else if (s === 'installed') row.append(el('span', { className: 'have', textContent: 'Installed' }));
  else row.append(el('button', { className: 'btn', textContent: s === 'update' ? 'Update' : 'Install', ariaLabel: `${s === 'update' ? 'Update' : 'Install'} ${i.name}`, onclick: () => install([i.id]) }), el('span', { className: 'off', textContent: mb(part.size) }));
  if (!g && (s === 'installed' || s === 'update') && !part.installer) row.append(el('button', { className: 'link', textContent: 'Remove', ariaLabel: `Remove ${i.name}`, onclick: () => remove(i) }));
  const a = el('article', {}, pic, el('h2', {}, i.name, isNew(i) && el('span', { className: 'new', textContent: 'New' })), el('p', { textContent: i.about }), row);
  a.dataset.id = i.id;
  return a;
}
const redraw = id => { const old = $('grid').querySelector(`[data-id="${id}"]`), i = items.find(x => x.id === id); if (old && i) old.replaceWith(card(i)); };
function draw() {
  const has = i => ['installed', 'update'].includes(status[i.id]);
  const groups = { All: () => true, Plugins: i => i.kind !== 'app', Apps: i => i.kind === 'app', Installed: has, Updates: i => status[i.id] === 'update' };
  const shown = Object.keys(groups).filter(k => !(k === 'Apps' || k === 'Plugins') || items.some(groups.Apps));
  if (!shown.includes(tab)) tab = 'All';
  $('tabs').replaceChildren(...shown.map(k => { const b = el('button', { textContent: `${k} ${items.filter(groups[k]).length}`, onclick: () => { tab = k; draw(); } }); b.setAttribute('aria-pressed', k === tab); return b; }));
  const q = $('find').value.trim().toLowerCase();
  const list = items.filter(i => groups[tab](i) && (!q || `${i.name} ${i.about}`.toLowerCase().includes(q)));
  $('grid').replaceChildren(...list.map(card));
  if (!list.length) $('grid').append(el('p', { className: 'empty', textContent: q ? 'Nothing matches that search.' : tab === 'Updates' ? 'Everything you have is up to date.' : tab === 'Installed' ? 'Nothing installed yet.' : 'Nothing here yet.' }));
  buttons();
}
function buttons() {
  const todo = items.filter(i => wants(status[i.id]) && !i[system].installer), ups = todo.filter(i => status[i.id] === 'update'), busy = Object.keys(going).length;
  const set = tab === 'Updates' ? ups : todo;
  $('all').hidden = !busy && !set.length; $('all').disabled = !!busy;
  const verb = tab === 'Updates' || ups.length === todo.length ? 'Update' : 'Install';
  $('all').textContent = busy ? `${count(busy, 'item')} to go` : set.length > 1 ? `${verb} all ${set.length}` : `${verb} 1`;
  $('all').onclick = () => install(set.map(i => i.id));
}
async function install(ids) {
  ids = ids.filter(id => !going[id]); if (!ids.length) return;
  note(''); ids.forEach(id => { going[id] = { text: 'Waiting', percent: 0 }; redraw(id); }); buttons();
  try {
    const r = await invoke('install', { ids });
    Object.assign(status, r.status);
    const bad = Object.keys(r.failed), ok = ids.length - bad.length, name = id => items.find(i => i.id === id).name;
    const why = [...new Set(Object.values(r.failed))].join('\n');
    note((ok ? `${ok === 1 ? name(ids.find(id => !r.failed[id])) + ' is' : count(ok, 'item') + ' are'} ready. Rescan plugins in your DAW to see ${ok === 1 ? 'it' : 'them'}.` : '') + (bad.length ? `${ok ? '\n' : ''}${bad.length === 1 ? name(bad[0]) : count(bad.length, 'item')} didn\u2019t install. ${why}` : ''), bad.length && 'Try again', () => install(bad));
  } catch (e) { note(String(e), 'Try again', () => install(ids)); }
  ids.forEach(id => delete going[id]); draw();
}
async function remove(i) {
  going[i.id] = { text: 'Removing', percent: 100 }; redraw(i.id); buttons();
  try { status[i.id] = await invoke('uninstall', { id: i.id }); note(`${i.name} was removed.`, 'Install it again', () => install([i.id])); } catch (e) { note(String(e)); }
  delete going[i.id]; draw();
}
async function load(asked) {
  if (Object.keys(going).length) return;
  $('check').disabled = true; $('check').textContent = 'Checking\u2026';
  try {
    const before = new Set(items.map(i => i.id)), r = await invoke('load');
    if (!Object.keys(going).length) {
      items = r.list.items; status = r.status; system = r.system; version = r.version; draw();
      const fresh = before.size ? items.filter(i => !before.has(i.id)) : [], latest = r.list.app.version;
      $('about').textContent = `BTC Connect ${version}`;
      if (latest && latest.localeCompare(version, undefined, { numeric: true }) > 0) note(`BTC Connect ${latest} is out.`, 'Get it', () => invoke('open_site', { part: '#connect' }));
      else if (!r.online) note('You\u2019re offline, so this is the last list that loaded.', 'Try again', () => load(true));
      else if (fresh.length) note(`New: ${fresh.map(i => i.name).join(', ')}`);
      else if (asked) note('The list is up to date.');
    }
  } catch (e) { if (!items.length) $('grid').replaceChildren(el('p', { className: 'empty', textContent: String(e) })); note(items.length ? String(e) : '', 'Try again', () => load(true)); if (!items.length) $('grid').append(el('p', { className: 'empty' }, el('button', { className: 'btn', textContent: 'Try again', onclick: () => load(true) }))); }
  $('check').disabled = false; $('check').textContent = 'Check for new plugins';
}
listen('progress', ({ payload: p }) => {
  if (!going[p.id]) return;
  going[p.id] = p.step === 'install' ? { text: 'Installing', percent: 100 } : { text: `${p.percent}%`, percent: p.percent };
  redraw(p.id);
});
$('find').oninput = draw;
$('check').onclick = () => load(true);
$('site').onclick = () => invoke('open_site', { part: '' });
load(); setInterval(load, 30 * 60e3);
