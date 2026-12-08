
/* ---------- Injection boot, menu picker, Premium (list) menu ---------- */
/* The Premium menu is a second renderer over the same PAGES data and the same
   st / keyBinds / colorSlots state, so both menus always show and write the
   same settings and the same CoreRR.cfg. */

const pmRoot = byId('pmRoot'), pmList = byId('pmList'), pmTabs = byId('pmTabs'), pmPill = byId('pmPill');
const pmTtl = byId('pmTtl'), pmSub = byId('pmSub'), pmBack = byId('pmBack'), pmFootPg = byId('pmFootPg');

const PM_TABS = [
  ['COMBAT',   ['aim', 'trigger']],
  ['VISUALS',  ['visuals', 'world', 'radar', 'friends']],
  ['MISC',     ['misc']],
  ['PALETTE',  ['palette']],
  ['SETTINGS', ['keybinds', 'config']],
];
/* Any page that is not named above still has to stay reachable. */
for (const p of PAGES) if (!PM_TABS.some(t => t[1].includes(p.id))) PM_TABS[2][1].push(p.id);

const PM_CHEV = '<svg class="pm-chev" viewBox="0 0 24 24" width="12" height="12"><path d="M9 6l6 6-6 6"/></svg>';
const PM_BACK_ICO = '<svg viewBox="0 0 24 24" width="11" height="11" fill="none" stroke="currentColor" stroke-width="2.4"><path d="M15 6l-6 6 6 6"/></svg>';

const PM = { stage: 'boot', tab: 0, page: null, sel: 0, selByView: {}, pick: 0, rows: [] };

function pmTabLabel(ti) {
  const n = PM_TABS[ti][0];
  return n.charAt(0) + n.slice(1).toLowerCase();
}

function pmStage(s) {
  PM.stage = s;
  pmRoot.dataset.stage = s;
  document.body.classList.toggle('pm-basic', s === 'basic');
  if (s === 'premium') pmRender(true);
  if (s === 'pick') pmPaintPick();
}

/* ---------- Row model ---------- */
function pmTabPages(ti) {
  return PM_TABS[ti][1].map(id => PAGES.find(p => p.id === id)).filter(Boolean);
}
function pmTabIsFlat(ti) {
  return pmTabPages(ti).length === 1;
}
function pmCurrentPage() {
  if (PM.page) return PAGES.find(p => p.id === PM.page) || null;
  if (pmTabIsFlat(PM.tab)) return pmTabPages(PM.tab)[0] || null;
  return null;
}

function pmRowsRoot() {
  return pmTabPages(PM.tab).map(p => ({ k: 'page', l: p.name, id: p.id }));
}

function pmRowsPage(page) {
  const rows = [];
  for (const col of page.cols) {
    for (const card of col) {
      const items = card.items || [];
      rows.push({ k: 'sect', l: card.title });
      for (const it of items) {
        if (it.t === 'g') rows.push({ k: 'sect', l: it.l });
        else if (it.t === 'c') rows.push({ k: 'c', key: it.k, l: it.l, slot: it.colorSlot });
        else if (it.t === 's') rows.push({ k: 's', key: it.k, l: it.l, min: it.min, max: it.max, step: it.step, unit: it.unit, scale: it.scale || 1 });
        else if (it.t === 'd') rows.push({ k: 'd', key: it.k, l: it.l, opts: it.opts });
        else if (it.t === 'k') rows.push({ k: 'k', key: it.k, l: it.l });
        else if (it.t === 'st') rows.push({ k: 'st', id: it.id, l: it.l });
      }
      if (card.tiers) for (const [k, lbl] of TIERS) rows.push({ k: 'c', key: k, l: lbl });
      if (card.palette) for (const [n, slot] of card.palette) rows.push({ k: 'col', slot: String(slot), l: n, page: page.id });
      if (card.custom) rows.push({ k: 'jump', l: 'Open ' + card.title, page: page.id });
      if (card.preview && !items.length && !card.tiers && !card.palette && !card.custom)
        rows.push({ k: 'jump', l: 'Open ' + card.title, page: page.id });
    }
  }
  return rows;
}

function pmViewKey() {
  const p = pmCurrentPage();
  return p ? 'p:' + p.id : 't:' + PM.tab;
}

function pmBuildRows() {
  const page = pmCurrentPage();
  PM.rows = page ? pmRowsPage(page) : pmRowsRoot();
}

function pmSelectable(i) {
  const r = PM.rows[i];
  return Boolean(r) && r.k !== 'sect' && r.k !== 'st';
}

function pmFirstSelectable(from, dir) {
  for (let i = from; i >= 0 && i < PM.rows.length; i += dir) if (pmSelectable(i)) return i;
  for (let i = dir > 0 ? 0 : PM.rows.length - 1; i >= 0 && i < PM.rows.length; i += dir) if (pmSelectable(i)) return i;
  return -1;
}

/* ---------- Value rendering ---------- */
function pmSliderText(r) {
  const ui = Number(st[r.key] ?? 0) / r.scale;
  if (r.key === 'aa_smooth' && ui === 0) return '0 (Snap)';
  if (r.unit === ' m' && ui === 0) return 'Unlimited';
  return ui + r.unit;
}

function pmRowHTML(r) {
  if (r.k === 'page' || r.k === 'jump') return `<span class="pm-lbl">${r.l}</span>${PM_CHEV}`;
  if (r.k === 'c') {
    const on = Boolean(st[r.key]);
    const dot = (r.slot !== null && r.slot !== undefined)
      ? `<span class="dot" style="--c:${colorSlots[String(r.slot)] || '#ffffff'}"></span>` : '';
    return `<span class="check${on ? ' on' : ''}">${CHECK}</span><span class="pm-lbl">${r.l}</span>` +
           `<span class="pm-val">${on ? 'On' : 'Off'}</span>${dot}`;
  }
  if (r.k === 's') {
    const ui = Number(st[r.key] ?? 0) / r.scale;
    const pct = r.max > r.min ? ((ui - r.min) / (r.max - r.min)) * 100 : 0;
    return `<span class="pm-lbl">${r.l}</span><span class="pm-track"><i style="width:${pct.toFixed(1)}%"></i></span>` +
           `<span class="pm-ar">‹</span><span class="pm-val pm-val-tight">${pmSliderText(r)}</span><span class="pm-ar">›</span>`;
  }
  if (r.k === 'd') {
    const cur = Number(st[r.key] ?? (r.opts[0] ? r.opts[0][0] : 0));
    const found = r.opts.find(o => o[0] === cur);
    return `<span class="pm-lbl">${r.l}</span><span class="pm-ar pm-ar-push">‹</span>` +
           `<span class="pm-val pm-val-tight">${found ? found[1] : '-'}</span><span class="pm-ar">›</span>`;
  }
  if (r.k === 'k') {
    const slot = keyBinds[r.key];
    const arm = activeBindKey === r.key;
    return `<span class="pm-lbl">${r.l}</span><span class="key pm-key${arm ? ' listening' : ''}">${arm ? '...' : keyName(slot ? slot.val : 0)}</span>`;
  }
  if (r.k === 'st') {
    const el = byId(r.id);
    return `<span class="pm-lbl">${r.l}</span><span class="pm-val">${el ? el.textContent : ''}</span>`;
  }
  if (r.k === 'col') {
    const hex = colorSlots[r.slot] || '#ffffff';
    return `<span class="dot" style="--c:${hex}"></span><span class="pm-lbl">${r.l}</span><span class="pm-val">${hex.toUpperCase()}</span>`;
  }
  return `<span class="pm-lbl">${r.l}</span>`;
}

/* ---------- Render ---------- */
function pmPaintTabs() {
  pmTabs.textContent = '';
  PM_TABS.forEach(([name], i) => {
    const b = document.createElement('div');
    b.className = 'pm-tab' + (i === PM.tab ? ' on' : '');
    b.textContent = name;
    b.addEventListener('click', () => pmGoTab(i));
    pmTabs.appendChild(b);
  });
}

function pmMovePill() {
  const sel = pmList.querySelector('.pm-row.sel');
  if (!sel) { pmPill.style.opacity = 0; return; }
  pmPill.style.opacity = 1;
  pmPill.style.height = sel.offsetHeight + 'px';
  pmPill.style.transform = `translateY(${sel.offsetTop - 4}px)`;
}

function pmRender(animate) {
  if (PM.stage !== 'premium') return;
  pmBuildRows();
  if (!pmSelectable(PM.sel)) PM.sel = pmFirstSelectable(PM.sel, 1);
  pmPaintTabs();

  const page = pmCurrentPage();
  const flat = pmTabIsFlat(PM.tab);
  const deep = Boolean(page) && !flat;
  pmTtl.textContent = deep ? page.name : pmTabLabel(PM.tab);
  pmSub.textContent = deep ? pmTabLabel(PM.tab) : (page ? page.crumb : pmTabPages(PM.tab).length + ' pages');
  pmBack.innerHTML = PM_BACK_ICO + (deep ? 'Back' : 'Menus');

  pmList.textContent = '';
  pmList.appendChild(pmPill);
  let ri = 0;
  PM.rows.forEach((row, i) => {
    const el = document.createElement('div');
    el.style.setProperty('--r', Math.min(ri++, 20));
    if (row.k === 'sect') {
      el.className = 'pm-sect';
      el.textContent = row.l;
    } else {
      const off = row.k === 'c' && !st[row.key];
      el.className = 'pm-row' + (i === PM.sel ? ' sel' : '') + (off ? ' off' : '');
      el.innerHTML = pmRowHTML(row);
      el.addEventListener('mouseenter', () => { if (PM.sel !== i) { PM.sel = i; pmRender(false); } });
      el.addEventListener('click', () => { PM.sel = i; pmActivate(); });
    }
    pmList.appendChild(el);
  });

  const total = PM.rows.filter((_, i) => pmSelectable(i)).length;
  const pos = PM.rows.slice(0, PM.sel + 1).filter((_, i) => pmSelectable(i)).length;
  pmFootPg.textContent = total ? pos + ' / ' + total : '0 / 0';

  if (animate) {
    pmList.classList.remove('enter');
    void pmList.offsetWidth;
    pmList.classList.add('enter');
  }
  const sel = pmList.querySelector('.pm-row.sel');
  if (sel) sel.scrollIntoView({ block: 'nearest' });
  pmMovePill();
}

function pmPaintPick() {
  [...byId('pmPick').querySelectorAll('.pm-card')].forEach((c, i) => c.classList.toggle('sel', i === PM.pick));
}

/* ---------- Actions ---------- */
function pmSet(key, raw) {
  setControlUI(key, raw);
  send('set:' + key + ':' + raw);
  afterSettingChanged(key, raw);
  pmRender(false);
}

function pmStep(r, dir) {
  if (r.k === 's') {
    const ui = Number(st[r.key] ?? 0) / r.scale;
    const next = Math.min(r.max, Math.max(r.min, ui + dir * r.step));
    pmSet(r.key, Math.round(next * r.scale));
    return true;
  }
  if (r.k === 'd') {
    const cur = Number(st[r.key] ?? (r.opts[0] ? r.opts[0][0] : 0));
    let idx = r.opts.findIndex(o => o[0] === cur);
    if (idx < 0) idx = 0;
    idx = (idx + dir + r.opts.length) % r.opts.length;
    pmSet(r.key, r.opts[idx][0]);
    return true;
  }
  return false;
}

function pmJumpToBasic(pageId, label) {
  pmStage('basic');
  show(pageId);
  if (!label) return;
  const pg = byId('p-' + pageId);
  if (!pg) return;
  const match = [...pg.querySelectorAll('[data-s]')].find(el => (el.dataset.label || '').toLowerCase() === label.toLowerCase());
  if (match) {
    match.scrollIntoView({ behavior: 'smooth', block: 'center' });
    match.classList.add('pulse-hit');
    setTimeout(() => match.classList.remove('pulse-hit'), 1200);
  }
}

function pmActivate() {
  const r = PM.rows[PM.sel];
  if (!r) return;
  if (r.k === 'page') {
    PM.selByView[pmViewKey()] = PM.sel;
    PM.page = r.id;
    pmBuildRows();
    PM.sel = pmFirstSelectable(0, 1);
    pmRender(true);
    return;
  }
  if (r.k === 'c') { pmSet(r.key, st[r.key] ? 0 : 1); return; }
  if (r.k === 'd') { pmStep(r, 1); return; }
  if (r.k === 's') return;
  if (r.k === 'k') { activeBindKey = activeBindKey === r.key ? null : r.key; paintKeys(); pmRender(false); return; }
  if (r.k === 'col') { pmJumpToBasic(r.page, r.l); return; }
  if (r.k === 'jump') { pmJumpToBasic(r.page, ''); return; }
}

function pmGoBack() {
  if (PM.page && !pmTabIsFlat(PM.tab)) {
    const prev = PM.page;
    PM.page = null;
    pmBuildRows();
    const back = PM.rows.findIndex(x => x.k === 'page' && x.id === prev);
    PM.sel = back >= 0 ? back : pmFirstSelectable(0, 1);
    pmRender(true);
    return;
  }
  pmStage('pick');
}

function pmGoTab(i) {
  if (PM.stage !== 'premium') return;
  PM.selByView[pmViewKey()] = PM.sel;
  PM.tab = (i + PM_TABS.length) % PM_TABS.length;
  PM.page = null;
  pmBuildRows();
  const remembered = PM.selByView[pmViewKey()];
  PM.sel = pmSelectable(remembered) ? remembered : pmFirstSelectable(0, 1);
  pmRender(true);
}

function pmMove(dir) {
  const next = pmFirstSelectable(PM.sel + dir, dir);
  if (next >= 0) { PM.sel = next; pmRender(false); }
}

/* ---------- Keyboard ---------- */
const PM_NAV_KEYS = new Set(['ArrowUp', 'ArrowDown', 'ArrowLeft', 'ArrowRight', 'Enter', 'Escape',
  'Backspace', 'Tab', 'PageUp', 'PageDown', 'Home', 'End', 'q', 'Q', 'e', 'E', ' ', '/']);

window.addEventListener('keydown', e => {
  /* The keybind capture handler above always preventDefaults the key it ate and
     clears activeBindKey before this listener runs on the same event. */
  if (e.defaultPrevented) return;
  if (e.key === 'F1') {
    e.preventDefault(); e.stopPropagation();
    activeBindKey = null; paintKeys();
    pmStage('pick');
    return;
  }
  if (PM.stage === 'basic' || PM.stage === 'boot') return;
  if (activeBindKey) return;

  if (PM.stage === 'pick') {
    if (!['ArrowLeft', 'ArrowRight', 'Enter', 'Escape', 'Tab', ' '].includes(e.key)) return;
    e.preventDefault(); e.stopPropagation();
    if (e.key === 'ArrowLeft') { PM.pick = 0; pmPaintPick(); }
    else if (e.key === 'ArrowRight') { PM.pick = 1; pmPaintPick(); }
    else if (e.key === 'Tab') { PM.pick = PM.pick ? 0 : 1; pmPaintPick(); }
    else if (e.key === 'Enter' || e.key === ' ') pmStage(PM.pick === 0 ? 'premium' : 'basic');
    else if (e.key === 'Escape') send('close:');
    return;
  }

  if (!PM_NAV_KEYS.has(e.key)) return;
  e.preventDefault(); e.stopPropagation();
  const row = PM.rows[PM.sel];
  if (e.key === 'ArrowUp') pmMove(-1);
  else if (e.key === 'ArrowDown') pmMove(1);
  else if (e.key === 'Home') { PM.sel = pmFirstSelectable(0, 1); pmRender(false); }
  else if (e.key === 'End') { PM.sel = pmFirstSelectable(PM.rows.length - 1, -1); pmRender(false); }
  else if (e.key === 'Tab') pmGoTab(PM.tab + (e.shiftKey ? -1 : 1));
  else if (e.key === 'PageUp' || e.key === 'q' || e.key === 'Q') pmGoTab(PM.tab - 1);
  else if (e.key === 'PageDown' || e.key === 'e' || e.key === 'E') pmGoTab(PM.tab + 1);
  else if (e.key === 'ArrowLeft') { if (!row || !pmStep(row, -1)) pmGoBack(); }
  else if (e.key === 'ArrowRight') { if (!row || !pmStep(row, 1)) pmActivate(); }
  else if (e.key === 'Enter' || e.key === ' ') pmActivate();
  else if (e.key === 'Backspace') pmGoBack();
  else if (e.key === 'Escape') { if (PM.page && !pmTabIsFlat(PM.tab)) pmGoBack(); else send('close:'); }
}, true);

byId('pmPick').querySelectorAll('.pm-card').forEach((card, i) => {
  card.addEventListener('mouseenter', () => { PM.pick = i; pmPaintPick(); });
  card.addEventListener('click', () => { PM.pick = i; pmStage(card.dataset.pick); });
});
pmBack.addEventListener('click', e => { e.stopPropagation(); pmGoBack(); });
makeDragHandle(byId('pmCrumb'));
pmList.addEventListener('scroll', pmMovePill);

/* ---------- Keep both menus in sync ---------- */
const pmOrigSetControlUI = setControlUI;
setControlUI = function (key, rawVal) { pmOrigSetControlUI(key, rawVal); pmRender(false); };
const pmOrigPaintKeys = paintKeys;
paintKeys = function () { pmOrigPaintKeys(); pmRender(false); };
const pmOrigSetSlotColorUI = setSlotColorUI;
setSlotColorUI = function (slot, hex, emit) { pmOrigSetSlotColorUI(slot, hex, emit); pmRender(false); };

/* ---------- Injection boot ---------- */
const PM_BOOT_STEPS = [
  [18, 'Mapping module...'],
  [42, 'Resolving offsets...'],
  [66, 'Hooking present...'],
  [88, 'Starting menu...'],
  [100, 'Loading...'],
];

function pmBoot() {
  const fill = byId('pmBootFill'), txt = byId('pmBootTxt'), pct = byId('pmBootPct');
  let i = 0;
  const tick = () => {
    if (i >= PM_BOOT_STEPS.length) {
      txt.textContent = 'Menu successfully Injectet :)';
      txt.classList.add('done');
      setTimeout(() => pmStage('pick'), 900);
      return;
    }
    const [p, label] = PM_BOOT_STEPS[i++];
    fill.style.width = p + '%';
    pct.textContent = p + '%';
    txt.textContent = label;
    setTimeout(tick, 420);
  };
  setTimeout(tick, 260);
}

pmStage('boot');
pmBoot();
