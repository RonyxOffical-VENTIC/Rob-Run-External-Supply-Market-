import { useCallback, useEffect, useMemo, useState } from 'react';
import { useLocation, useNavigate } from 'react-router-dom';
import Icon from '../lib/Icon.jsx';
import { API_CONFIG, SITE } from '../config.js';
import { EVENT_TYPES, api, generateKey, sanitizePrefix, shortUA } from '../lib/api.js';
import AppShell from '../components/AppShell.jsx';
import { Badge, Btn, Logo, fmtDate, fmtDateTime, useCopy, useModal, useToast } from '../components/ui.jsx';

const durLabel = (d) => (d ? `${d} day${d > 1 ? 's' : ''}` : 'Lifetime');
const match = (q, ...vals) => !q || vals.some((v) => String(v || '').toLowerCase().includes(q));
const licStatus = (l) => (l.status === 'revoked' || l.blacklisted ? 'revoked' : l.status);
function StatusBadge({ l }) {
  if (licStatus(l) === 'revoked') return <Badge color="red">Revoked</Badge>;
  if (l.status === 'unused') return <Badge color="blue">Unused</Badge>;
  if (l.expiresAt && l.expiresAt < Date.now()) return <Badge color="amber">Expired</Badge>;
  return <Badge color="green">Active</Badge>;
}
const TYPE = { user: ['blue', 'User'], license: ['amber', 'License'], hwid: ['red', 'HWID'], ip: ['red', 'IP'] };
const DAY = 86400000;

function download(name, text, type) {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([text], { type }));
  a.download = name; a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 1000);
}

function Seg({ value, onChange, options }) {
  return (
    <div className="seg">
      {options.map(([v, l]) => <button key={v} type="button" className={value === v ? 'active' : ''} onClick={() => onChange(v)}>{l}</button>)}
    </div>
  );
}
function Search({ value, onChange, placeholder }) {
  return <div className="input-wrap search"><Icon name="search" /><input className="input" value={value} onChange={(e) => onChange(e.target.value)} placeholder={placeholder} /></div>;
}
const Empty = ({ icon, cols, children }) => <tr><td colSpan={cols}><div className="empty"><Icon name={icon} />{children}</div></td></tr>;

/* ---------------- Gate ---------------- */
function Gate({ onEnter }) {
  const toast = useToast();
  const [f, setF] = useState({ username: '', password: '' }); const [busy, setBusy] = useState(false);
  const submit = async (e) => {
    e.preventDefault(); setBusy(true);
    try { onEnter(await api.admin.login(f)); }
    catch (err) { toast('error', 'Access denied', err.message); }
    finally { setBusy(false); }
  };
  return (
    <div style={{ minHeight: '100vh', display: 'grid', placeItems: 'center', padding: 24 }}>
      <div className="card panel" style={{ width: '100%', maxWidth: 420, padding: 34 }}>
        <Logo />
        <h1 style={{ fontSize: 26, margin: '26px 0 6px' }}>Admin access</h1>
        <p className="muted" style={{ margin: '0 0 24px', fontSize: 14.5 }}>Restricted area. Authorised staff only.</p>
        <form onSubmit={submit} noValidate>
          <div className="field"><label>Username</label><div className="input-wrap"><Icon name="user" /><input className="input" value={f.username} onChange={(e) => { const v = e.target.value; setF((p) => ({ ...p, username: v })); }} autoComplete="username" /></div></div>
          <div className="field"><label>Password</label><div className="input-wrap"><Icon name="lock" /><input className="input" type="password" value={f.password} onChange={(e) => { const v = e.target.value; setF((p) => ({ ...p, password: v })); }} autoComplete="current-password" /></div></div>
          <Btn type="submit" className="btn-primary btn-block btn-lg" loading={busy}>Sign in</Btn>
        </form>
      </div>
    </div>
  );
}

/* ---------------- Views ---------------- */
function Dashboard({ data, go }) {
  const copy = useCopy();
  const { licenses: L, users: U, blacklist: B } = data;
  const kpis = [
    ['Registered users', U.length, 'users', `${U.filter((u) => u.discord).length} with Discord`],
    ['Total licenses', L.length, 'key', `${L.filter((l) => l.status === 'unused').length} unused`],
    ['Active licenses', L.filter((l) => l.status === 'active').length, 'activity', 'currently redeemed'],
    ['Blacklisted', B.length, 'ban', 'users · licenses · HWIDs · IPs'],
  ];
  const E = data.events, since = Date.now() - DAY;
  const sec = [
    ['Sign-ins (24h)', E.filter((e) => e.type === 'login' && e.createdAt > since).length, 'logout', 'successful'],
    ['Failed sign-ins (24h)', E.filter((e) => e.type === 'login_failed' && e.createdAt > since).length, 'alert', 'wrong password / unknown user'],
    ['Flagged IPs', data.ips.filter((r) => r.flags.length && !r.blacklisted).length, 'globe', 'multi-account or brute force'],
    ['Downloads (24h)', E.filter((e) => e.type === 'download' && e.createdAt > since).length, 'download', 'loader downloads'],
  ];
  return (
    <>
      <div className="grid-4">
        {kpis.map(([t, v, ic, s]) => <div key={t} className="card kpi"><div className="k-top">{t}<span className="k-icon"><Icon name={ic} /></span></div><b>{v}</b><small>{s}</small></div>)}
      </div>
      <div className="grid-4">
        {sec.map(([t, v, ic, s], i) => (
          <div key={t} className="card kpi" style={{ cursor: 'pointer' }} onClick={() => go(i === 2 ? 'ips' : 'activity')}>
            <div className="k-top">{t}<span className="k-icon"><Icon name={ic} /></span></div>
            <b style={{ color: (i === 1 || i === 2) && v ? 'var(--amber)' : undefined }}>{v}</b><small>{s}</small>
          </div>
        ))}
      </div>
      <div className="grid-2">
        <div className="card panel">
          <div className="panel-head"><div><h3>Recent licenses</h3><p>Latest generated keys</p></div><button className="btn btn-subtle btn-sm" onClick={() => go('generator')}><Icon name="plus" /> Generate</button></div>
          <div className="gen-output">
            {L.length ? [...L].sort((a, b) => b.createdAt - a.createdAt).slice(0, 6).map((l) => (
              <div key={l.key} className="gen-key"><span>{l.key}</span><StatusBadge l={l} /><button className="icon-btn" title="Copy" onClick={() => copy(l.key)}><Icon name="copy" /></button></div>
            )) : <div className="empty">No licenses yet.</div>}
          </div>
        </div>
        <div className="card panel">
          <div className="panel-head"><div><h3>Newest users</h3><p>Latest registrations</p></div><button className="btn btn-subtle btn-sm" onClick={() => go('users')}>View all</button></div>
          <div className="info-list">
            {U.length ? [...U].sort((a, b) => b.createdAt - a.createdAt).slice(0, 6).map((u) => (
              <div key={u.id} className="info-row">
                <span style={{ display: 'flex', alignItems: 'center', gap: 10, color: 'var(--text)' }}><span className="avatar" style={{ width: 28, height: 28, borderRadius: 8, fontSize: 12 }}>{u.username[0].toUpperCase()}</span>{u.username}</span>
                <b style={{ color: 'var(--text-3)', fontSize: 13 }}>{fmtDate(u.createdAt)}</b>
              </div>
            )) : <div className="empty">No users yet.</div>}
          </div>
        </div>
      </div>
    </>
  );
}

function Generator({ refresh }) {
  const toast = useToast(); const copy = useCopy();
  const [prefix, setPrefix] = useState(''); const [dur, setDur] = useState(30); const [count, setCount] = useState(5);
  const [busy, setBusy] = useState(false); const [out, setOut] = useState(null);
  const [body, setBody] = useState(() => generateKey(''));
  useEffect(() => { const id = setInterval(() => setBody(generateKey('')), 2200); return () => clearInterval(id); }, []);
  const p = sanitizePrefix(prefix);
  const submit = async (e) => {
    e.preventDefault();
    const n = Math.max(1, Math.min(500, parseInt(count, 10) || 1));
    setBusy(true);
    try {
      const { keys } = await api.admin.generateLicenses({ prefix: p, count: n, durationDays: +dur });
      setOut({ keys, meta: `${keys.length} key${keys.length > 1 ? 's' : ''} · ${durLabel(+dur)}${p ? ' · prefix ' + p : ''}` });
      toast('success', 'Licenses generated', `${keys.length} new key(s) created.`);
      refresh();
    } catch (err) { toast('error', 'Generation failed', err.message); }
    finally { setBusy(false); }
  };
  return (
    <div className="grid-2">
      <div className="card panel">
        <div className="panel-head"><div><h3>License Generator</h3><p>Format: <span className="mono">PREFIX-XXXX-XXXX-XXXX</span></p></div></div>
        <form onSubmit={submit} noValidate>
          <div className="key-preview" style={{ marginBottom: 22 }}><small>Live preview</small><div className="kp">{p && <><em>{p}</em>-</>}{body}</div></div>
          <div className="field">
            <label>License prefix <span className="hint">optional · A–Z, 0–9 · max 12</span></label>
            <input className="input mono" value={prefix} onChange={(e) => setPrefix(sanitizePrefix(e.target.value))} placeholder="e.g. VANGUARD" maxLength={12} autoComplete="off" />
          </div>
          <div className="grid-2" style={{ gap: 14 }}>
            <div className="field"><label>Duration</label>
              <select className="input" value={dur} onChange={(e) => setDur(e.target.value)}>
                {SITE.durations.map((d) => <option key={d} value={d}>{durLabel(d)}</option>)}
              </select>
            </div>
            <div className="field"><label>Amount <span className="hint">1 – 500</span></label><input className="input" type="number" min={1} max={500} value={count} onChange={(e) => setCount(e.target.value)} /></div>
          </div>
          <Btn type="submit" className="btn-primary btn-lg btn-block" loading={busy}><Icon name="sparkles" /> Generate licenses</Btn>
        </form>
      </div>
      <div className="card panel">
        <div className="panel-head">
          <div><h3>Generated keys</h3><p>{out ? out.meta : 'Nothing generated yet.'}</p></div>
          <div style={{ display: 'flex', gap: 8 }}>
            <button className="btn btn-subtle btn-sm" disabled={!out} onClick={() => copy(out.keys.join('\n'))}><Icon name="copy" /> Copy all</button>
            <button className="btn btn-subtle btn-sm" disabled={!out} onClick={() => download(`licenses-${Date.now()}.txt`, out.keys.join('\n'), 'text/plain')}><Icon name="download" /> .txt</button>
          </div>
        </div>
        <div className="gen-output">
          {out ? out.keys.map((k, i) => (
            <div key={k} className="gen-key" style={{ animationDelay: `${Math.min(i, 20) * 30}ms` }}><span>{k}</span><button className="icon-btn" title="Copy" onClick={() => copy(k)}><Icon name="copy" /></button></div>
          )) : <div className="empty"><Icon name="key" />Generated keys will appear here.</div>}
        </div>
      </div>
    </div>
  );
}

function useBlacklistPrompt(refresh) {
  const toast = useToast(); const modal = useModal();
  return async (type, value) => {
    const reason = await modal({ title: `Blacklist ${TYPE[type][1].toLowerCase()}?`, text: value, field: { label: 'Reason', placeholder: 'e.g. Chargeback, key sharing…' }, confirm: 'Blacklist', danger: true });
    if (reason === false) return;
    try { await api.admin.addBlacklist({ type, value, reason: reason.trim() }); toast('success', 'Blacklisted', value); refresh(); }
    catch (err) { toast('error', 'Error', err.message); }
  };
}

function Licenses({ data, refresh }) {
  const toast = useToast(); const modal = useModal(); const copy = useCopy();
  const blacklist = useBlacklistPrompt(refresh);
  const [q, setQ] = useState(''); const [f, setF] = useState('all');
  const rows = useMemo(() => {
    const s = q.trim().toLowerCase();
    return data.licenses.filter((l) => (f === 'all' || licStatus(l) === f) && match(s, l.key, l.username));
  }, [data.licenses, q, f]);
  const del = async (key) => {
    if (!(await modal({ title: 'Delete license?', text: `${key} will be permanently removed.`, confirm: 'Delete', danger: true }))) return;
    try { await api.admin.deleteLicense(key); toast('success', 'License deleted'); refresh(); } catch (err) { toast('error', 'Error', err.message); }
  };
  const exportCsv = () => {
    const csv = ['key,durationDays,status,user,createdAt,expiresAt'].concat(rows.map((l) =>
      [l.key, l.durationDays, licStatus(l), l.username || '', new Date(l.createdAt).toISOString(), l.expiresAt ? new Date(l.expiresAt).toISOString() : '']
        .map((v) => `"${String(v).replace(/"/g, '""')}"`).join(','))).join('\n');
    download(`licenses-${Date.now()}.csv`, csv, 'text/csv');
  };
  return (
    <div className="card panel">
      <div className="toolbar">
        <Search value={q} onChange={setQ} placeholder="Search key or user…" />
        <Seg value={f} onChange={setF} options={[['all', 'All'], ['unused', 'Unused'], ['active', 'Active'], ['revoked', 'Revoked']]} />
        <button className="btn btn-subtle btn-sm" onClick={exportCsv}><Icon name="download" /> Export CSV</button>
      </div>
      <div className="table-wrap"><table className="table">
        <thead><tr><th>License key</th><th>Duration</th><th>Status</th><th>User</th><th>Created</th><th /></tr></thead>
        <tbody>
          {rows.length ? rows.map((l) => (
            <tr key={l.key}>
              <td className="key">{l.key}</td><td>{durLabel(l.durationDays)}</td><td><StatusBadge l={l} /></td>
              <td>{l.username || <span style={{ color: 'var(--text-3)' }}>—</span>}</td><td>{fmtDate(l.createdAt)}</td>
              <td><div className="row-actions">
                <button className="icon-btn" title="Copy" onClick={() => copy(l.key)}><Icon name="copy" /></button>
                {!l.blacklisted && <button className="icon-btn" title="Blacklist" onClick={() => blacklist('license', l.key)}><Icon name="ban" /></button>}
                <button className="icon-btn" title="Delete" onClick={() => del(l.key)}><Icon name="trash" /></button>
              </div></td>
            </tr>
          )) : <Empty icon="key" cols={6}>No licenses found.</Empty>}
        </tbody>
      </table></div>
    </div>
  );
}

function Users({ data, refresh, track }) {
  const toast = useToast(); const modal = useModal();
  const blacklist = useBlacklistPrompt(refresh);
  const [q, setQ] = useState(''); const [f, setF] = useState('all');
  const s = q.trim().toLowerCase();
  const rows = data.users.filter((u) => (f === 'all' || (f === 'discord' && u.discord) || (f === 'banned' && u.blacklisted)) && match(s, u.username, u.discord && u.discord.username, u.hwid));
  const del = async (u) => {
    if (!(await modal({ title: 'Delete user?', text: `The account "${u.username}" will be permanently deleted. Their licenses remain in the system.`, confirm: 'Delete user', danger: true }))) return;
    try { await api.admin.deleteUser(u.id); toast('success', 'User deleted'); refresh(); } catch (err) { toast('error', 'Error', err.message); }
  };
  return (
    <div className="card panel">
      <div className="toolbar">
        <Search value={q} onChange={setQ} placeholder="Search username, Discord or HWID…" />
        <Seg value={f} onChange={setF} options={[['all', 'All'], ['discord', 'Discord linked'], ['banned', 'Blacklisted']]} />
      </div>
      <div className="table-wrap"><table className="table">
        <thead><tr><th>User</th><th>Licenses</th><th>Discord</th><th>HWID</th><th>Last IP</th><th>Registered</th><th>Last login</th><th /></tr></thead>
        <tbody>
          {rows.length ? rows.map((u) => (
            <tr key={u.id}>
              <td><div className="user-cell"><span className="avatar">{u.username[0].toUpperCase()}</span><div><b>{u.username}</b><small>{u.blacklisted ? <span style={{ color: 'var(--red)' }}>Blacklisted</span> : u.sample ? 'Sample data' : 'Customer'}</small></div></div></td>
              <td>{(u.licenses || []).length}</td>
              <td>{u.discord ? <Badge color="blue">@{u.discord.username}</Badge> : <Badge>Not linked</Badge>}</td>
              <td className="mono" style={{ fontSize: 12.5 }}>{u.hwid || '—'}</td>
              <td>{u.lastIp ? <><button className="ip-link" onClick={() => track(u.lastIp)}>{u.lastIp}</button>{u.ipCount > 1 && <div className="muted-sm">{u.ipCount} IPs total</div>}</> : '—'}</td>
              <td>{fmtDate(u.createdAt)}</td><td>{fmtDateTime(u.lastLogin)}</td>
              <td><div className="row-actions">
                {!u.blacklisted && <button className="icon-btn" title="Blacklist user" onClick={() => blacklist('user', u.username)}><Icon name="ban" /></button>}
                {u.hwid && !u.blacklisted && <button className="icon-btn" title="Blacklist HWID" onClick={() => blacklist('hwid', u.hwid)}><Icon name="cpu" /></button>}
                {u.lastIp && !u.blacklisted && <button className="icon-btn" title="Blacklist last IP" onClick={() => blacklist('ip', u.lastIp)}><Icon name="globe" /></button>}
                <button className="icon-btn" title="Delete user" onClick={() => del(u)}><Icon name="trash" /></button>
              </div></td>
            </tr>
          )) : <Empty icon="users" cols={8}>No users found.</Empty>}
        </tbody>
      </table></div>
    </div>
  );
}

function Blacklist({ data, refresh }) {
  const toast = useToast();
  const [form, setForm] = useState({ type: 'user', value: '', reason: '' }); const [busy, setBusy] = useState(false);
  const [q, setQ] = useState(''); const [f, setF] = useState('all');
  const s = q.trim().toLowerCase();
  const rows = data.blacklist.filter((b) => (f === 'all' || b.type === f) && match(s, b.value, b.reason));
  const add = async (e) => {
    e.preventDefault(); setBusy(true);
    try { await api.admin.addBlacklist({ ...form, reason: form.reason.trim() }); setForm({ type: form.type, value: '', reason: '' }); toast('success', 'Added to blacklist'); refresh(); }
    catch (err) { toast('error', 'Could not add entry', err.message); }
    finally { setBusy(false); }
  };
  const remove = async (id) => {
    try { await api.admin.removeBlacklist(id); toast('success', 'Entry removed'); refresh(); } catch (err) { toast('error', 'Error', err.message); }
  };
  return (
    <div className="grid-3">
      <div className="card panel">
        <div className="panel-head"><div><h3>Add entry</h3><p>Block a user, license, HWID or IP address.</p></div></div>
        <form onSubmit={add} noValidate>
          <div className="field"><label>Type</label><select className="input" value={form.type} onChange={(e) => { const v = e.target.value; setForm((p) => ({ ...p, type: v })); }}><option value="user">Username</option><option value="license">License key</option><option value="hwid">HWID</option><option value="ip">IP address</option></select></div>
          <div className="field"><label>Value</label><input className="input mono" value={form.value} onChange={(e) => { const v = e.target.value; setForm((p) => ({ ...p, value: v })); }} autoComplete="off" /></div>
          <div className="field"><label>Reason</label><textarea className="input" value={form.reason} onChange={(e) => { const v = e.target.value; setForm((p) => ({ ...p, reason: v })); }} placeholder="e.g. Chargeback, key sharing…" /></div>
          <Btn type="submit" className="btn-danger btn-block" loading={busy}><Icon name="ban" /> Add to blacklist</Btn>
        </form>
      </div>
      <div className="card panel span-2">
        <div className="toolbar">
          <Search value={q} onChange={setQ} placeholder="Search blacklist…" />
          <Seg value={f} onChange={setF} options={[['all', 'All'], ['user', 'Users'], ['license', 'Licenses'], ['hwid', 'HWID'], ['ip', 'IP']]} />
        </div>
        <div className="table-wrap"><table className="table">
          <thead><tr><th>Type</th><th>Value</th><th>Reason</th><th>Added</th><th /></tr></thead>
          <tbody>
            {rows.length ? rows.map((b) => (
              <tr key={b.id}>
                <td><Badge color={TYPE[b.type][0]}>{TYPE[b.type][1]}</Badge></td><td className="key">{b.value}</td><td>{b.reason}</td><td>{fmtDate(b.createdAt)}</td>
                <td><div className="row-actions"><button className="btn btn-subtle btn-sm" onClick={() => remove(b.id)}>Remove</button></div></td>
              </tr>
            )) : <Empty icon="shield" cols={5}>Blacklist is empty.</Empty>}
          </tbody>
        </table></div>
      </div>
    </div>
  );
}


/* ---------------- Tracking: activity log ---------------- */
function Activity({ data, refresh, focus, track }) {
  const [q, setQ] = useState(focus || ''); const [f, setF] = useState('all');
  useEffect(() => { setQ(focus || ''); }, [focus]);
  const s = q.trim().toLowerCase();
  const groups = { auth: ['login', 'login_failed', 'register', 'blocked', 'admin_login'], account: ['hwid_reset', 'password_change', 'license_redeem', 'discord_link', 'discord_unlink'], download: ['download'] };
  const rows = data.events.filter((e) => (f === 'all' || (f === 'failed' ? ['login_failed', 'blocked'].includes(e.type) : groups[f].includes(e.type))) && match(s, e.ip, e.username, e.type, e.meta));
  const exportCsv = () => {
    const csv = ['time,type,user,ip,userAgent,detail'].concat(rows.map((e) =>
      [new Date(e.createdAt).toISOString(), e.type, e.username || '', e.ip || '', e.ua || '', e.meta || ''].map((v) => `"${String(v).replace(/"/g, '""')}"`).join(','))).join('\n');
    download(`activity-${Date.now()}.csv`, csv, 'text/csv');
  };
  return (
    <div className="card panel">
      <div className="panel-head"><div><h3>Activity log</h3><p>Every sign-in, download and account change with IP address and device.</p></div><button className="btn btn-subtle btn-sm" onClick={refresh}><Icon name="refresh" /> Refresh</button></div>
      <div className="toolbar">
        <Search value={q} onChange={setQ} placeholder="Search IP, user or event…" />
        <Seg value={f} onChange={setF} options={[['all', 'All'], ['auth', 'Sign-ins'], ['failed', 'Failed / blocked'], ['account', 'Account'], ['download', 'Downloads']]} />
        <button className="btn btn-subtle btn-sm" onClick={exportCsv}><Icon name="download" /> Export CSV</button>
      </div>
      <div className="table-wrap"><table className="table">
        <thead><tr><th>Time</th><th>Event</th><th>User</th><th>IP address</th><th>Device</th><th>Detail</th></tr></thead>
        <tbody>
          {rows.length ? rows.slice(0, 300).map((e) => {
            const [c, l] = EVENT_TYPES[e.type] || ['gray', e.type];
            return (
              <tr key={e.id}>
                <td style={{ whiteSpace: 'nowrap' }}>{fmtDateTime(e.createdAt)}</td>
                <td><Badge color={c}>{l}</Badge></td>
                <td>{e.username || <span style={{ color: 'var(--text-3)' }}>—</span>}</td>
                <td>{e.ip ? <button className="ip-link" onClick={() => track(e.ip)}>{e.ip}</button> : '—'}</td>
                <td title={e.ua}>{shortUA(e.ua)}</td>
                <td className="muted-sm">{e.meta || (e.sample ? 'sample data' : '')}</td>
              </tr>
            );
          }) : <Empty icon="activity" cols={6}>No events found.</Empty>}
        </tbody>
      </table></div>
      {rows.length > 300 && <p className="muted-sm" style={{ margin: '12px 0 0' }}>Showing the latest 300 of {rows.length} events — use search or export for more.</p>}
    </div>
  );
}

/* ---------------- Tracking: IP addresses ---------------- */
const FLAG = { multi_account: ['amber', 'Multi-account'], brute_force: ['red', 'Brute force'] };
function Ips({ data, refresh, track }) {
  const toast = useToast();
  const blacklist = useBlacklistPrompt(refresh);
  const [q, setQ] = useState(''); const [f, setF] = useState('all');
  const s = q.trim().toLowerCase();
  const rows = data.ips.filter((r) => (f === 'all' || (f === 'flagged' && r.flags.length) || (f === 'blocked' && r.blacklisted)) && match(s, r.ip, ...r.users));
  const unblock = async (ip) => {
    const e = data.blacklist.find((b) => b.type === 'ip' && b.value === ip);
    if (!e) return;
    try { await api.admin.removeBlacklist(e.id); toast('success', 'IP unblocked', ip); refresh(); } catch (err) { toast('error', 'Error', err.message); }
  };
  return (
    <>
      <div className="notice info" style={{ margin: 0 }}><Icon name="info" /><div><b>How IP tracking works:</b> your backend records the client IP (<span className="mono">req.ip</span> behind your own reverse proxy) on every sign-in, registration and download. IPs used by several accounts are flagged as <b>multi-account</b>, IPs with 5+ failed sign-ins as <b>brute force</b>. Blocked IPs can no longer sign in, register or download. Mention IP logging in your privacy policy and delete old logs regularly.</div></div>
      <div className="card panel">
        <div className="toolbar">
          <Search value={q} onChange={setQ} placeholder="Search IP or username…" />
          <Seg value={f} onChange={setF} options={[['all', 'All'], ['flagged', 'Flagged'], ['blocked', 'Blocked']]} />
        </div>
        <div className="table-wrap"><table className="table">
          <thead><tr><th>IP address</th><th>Accounts</th><th>Events</th><th>Failed</th><th>Last device</th><th>Last seen</th><th>Flags</th><th /></tr></thead>
          <tbody>
            {rows.length ? rows.map((r) => (
              <tr key={r.ip}>
                <td><button className="ip-link" onClick={() => track(r.ip)}>{r.ip}</button></td>
                <td>{r.users.length ? r.users.join(', ') : <span style={{ color: 'var(--text-3)' }}>—</span>}</td>
                <td>{r.events}</td>
                <td style={{ color: r.failed ? 'var(--amber)' : undefined }}>{r.failed}</td>
                <td>{shortUA(r.ua)}</td>
                <td style={{ whiteSpace: 'nowrap' }}>{fmtDateTime(r.lastSeen)}</td>
                <td><div className="flag">{r.blacklisted && <Badge color="red">Blocked</Badge>}{r.flags.map((fl) => <Badge key={fl} color={FLAG[fl][0]}>{FLAG[fl][1]}</Badge>)}{!r.blacklisted && !r.flags.length && <Badge color="green">OK</Badge>}</div></td>
                <td><div className="row-actions">
                  <button className="icon-btn" title="Show activity" onClick={() => track(r.ip)}><Icon name="activity" /></button>
                  {r.blacklisted
                    ? <button className="btn btn-subtle btn-sm" onClick={() => unblock(r.ip)}>Unblock</button>
                    : <button className="icon-btn" title="Block IP" onClick={() => blacklist('ip', r.ip)}><Icon name="ban" /></button>}
                </div></td>
              </tr>
            )) : <Empty icon="globe" cols={8}>No IP addresses recorded.</Empty>}
          </tbody>
        </table></div>
      </div>
    </>
  );
}

/* ---------------- Releases (customer downloads + loader auto-update) ---------------- */
function Releases({ data, refresh }) {
  const toast = useToast(); const modal = useModal();
  const empty = { version: '', channel: 'stable', fileName: '', url: '', size: '', sha256: '', notes: '' };
  const [mode, setMode] = useState('upload'); // upload = file is hosted here and signed; url = external file
  const [f, setF] = useState(empty); const [file, setFile] = useState(null);
  const [progress, setProgress] = useState(null); const [busy, setBusy] = useState(false);
  const set = (k) => (e) => { const v = e.target.value; setF((p) => ({ ...p, [k]: v })); };
  const pick = (e) => {
    const picked = e.target.files && e.target.files[0];
    setFile(picked || null);
    if (picked) setF((p) => ({ ...p, fileName: picked.name }));
  };
  const publish = async (e) => {
    e.preventDefault(); setBusy(true); setProgress(null);
    try {
      let r;
      if (mode === 'upload') {
        if (!file) throw new Error('Choose the loader file to upload.');
        r = await api.admin.uploadRelease(file, f, setProgress);
      } else {
        r = await api.admin.publishRelease(f);
      }
      setF(empty); setFile(null);
      toast('success', 'Release published', r.signed ? `v${r.version} is signed and offered to customers and loaders.` : `v${r.version} is shown to customers (not signed: add SHA-256 and exact size in bytes to enable auto-update).`);
      refresh();
    } catch (err) { toast('error', 'Could not publish', err.message); }
    finally { setBusy(false); setProgress(null); }
  };
  const del = async (r) => {
    if (!(await modal({ title: `Delete v${r.version}?`, text: 'Customers and loaders will no longer be offered this release. The stored file is deleted.', confirm: 'Delete', danger: true }))) return;
    try { await api.admin.deleteRelease(r.id); toast('success', 'Release deleted'); refresh(); } catch (err) { toast('error', 'Error', err.message); }
  };
  const dl = data.events.filter((e) => e.type === 'download');
  return (
    <div className="grid-2">
      <div className="card panel">
        <div className="panel-head"><div><h3>Publish release</h3><p>Uploaded files are hashed and signed automatically. The loader updates itself from the newest signed release.</p></div></div>
        <div className="tabs" data-active={mode === 'url' ? 1 : 0} style={{ marginBottom: 18 }}>
          <span className="ind" />
          <button type="button" className={mode === 'upload' ? 'active' : ''} onClick={() => setMode('upload')}>Upload file</button>
          <button type="button" className={mode === 'url' ? 'active' : ''} onClick={() => setMode('url')}>External URL</button>
        </div>
        <form onSubmit={publish} noValidate>
          <div className="grid-2" style={{ gap: 14 }}>
            <div className="field"><label>Version</label><input className="input mono" value={f.version} onChange={set('version')} placeholder="1.2.0" /></div>
            <div className="field"><label>Channel</label><select className="input" value={f.channel} onChange={set('channel')}><option value="stable">Stable</option><option value="beta">Beta</option></select></div>
          </div>
          {mode === 'upload' ? (
            <div className="field"><label>Loader file</label><input className="input" type="file" onChange={pick} />
              {progress != null && <div className="pw-meter" style={{ marginTop: 8 }}><i style={{ background: 'var(--primary)', width: `${Math.round(progress * 100)}%` }} /></div>}
            </div>
          ) : (
            <>
              <div className="grid-2" style={{ gap: 14 }}>
                <div className="field"><label>File name</label><input className="input mono" value={f.fileName} onChange={set('fileName')} placeholder="SupplyWare.exe" /></div>
                <div className="field"><label>Size <span className="hint">exact bytes</span></label><input className="input mono" value={f.size} onChange={set('size')} placeholder="8347648" /></div>
              </div>
              <div className="field"><label>Download URL <span className="hint">https</span></label><input className="input mono" value={f.url} onChange={set('url')} placeholder="https://cdn.example.com/SupplyWare.exe" /></div>
              <div className="field"><label>SHA-256 <span className="hint">64 hex characters</span></label><input className="input mono" value={f.sha256} onChange={set('sha256')} placeholder="Get-FileHash .\SupplyWare.exe" /></div>
            </>
          )}
          <div className="field"><label>Changelog <span className="hint">one change per line</span></label><textarea className="input" rows={5} value={f.notes} onChange={set('notes')} placeholder={'Fixed …\nImproved …'} /></div>
          <Btn type="submit" className="btn-primary btn-block" loading={busy}><Icon name="plus" /> Publish release</Btn>
        </form>
      </div>
      <div style={{ display: 'grid', gap: 22, alignContent: 'start' }}>
        <div className="card panel">
          <div className="panel-head"><div><h3>Releases</h3><p>{data.releases.length} published · {dl.length} downloads logged</p></div></div>
          <div className="info-list">
            {data.releases.length ? data.releases.map((r, i) => (
              <div key={r.id} className="info-row">
                <span style={{ display: 'flex', alignItems: 'center', gap: 8, color: 'var(--text)', flexWrap: 'wrap' }}>
                  <b className="mono">v{r.version}</b>
                  {i === 0 && <Badge color="green">Latest</Badge>}
                  {r.channel === 'beta' && <Badge color="amber">Beta</Badge>}
                  {!r.hasFile && <Badge color="red">No file</Badge>}
                  {r.hosted && <Badge>Hosted</Badge>}
                  {r.hasFile && !r.signed && <Badge color="amber">Unsigned</Badge>}
                </span>
                <b style={{ display: 'flex', alignItems: 'center', gap: 10, color: 'var(--text-3)', fontSize: 13 }}>
                  {fmtDate(r.createdAt)}<span className="muted-sm">{dl.filter((e) => e.meta === r.version || e.meta === `${r.version} (update)`).length} ↓</span>
                  <button className="icon-btn" title="Delete" onClick={() => del(r)}><Icon name="trash" /></button>
                </b>
              </div>
            )) : <div className="empty"><Icon name="download" />No releases yet.</div>}
          </div>
        </div>
        <div className="notice info" style={{ margin: 0 }}><Icon name="info" /><div>Customers download the newest <b>stable</b> release from the panel. The loader asks <span className="mono">/api/loader/update</span> and only receives releases that are signed, so always upload the file here (or provide SHA-256 and exact size for external files).</div></div>
      </div>
    </div>
  );
}

const ENDPOINTS = [
  ['POST', '/loader/auth', 'username, password, hwid, version → token'],
  ['GET', '/loader/check', 'Bearer token → license still valid'],
  ['GET', '/loader/update', 'Bearer token · ?channel&current → signed update'],
  ['GET', '/update-key', 'public ed25519 key'],
  ['GET', '/status', 'health + latest stable version'],
];
function Integration() {
  const copy = useCopy();
  const c = API_CONFIG;
  const [key, setKey] = useState(null);
  useEffect(() => { fetch(`${c.baseUrl}/update-key`).then((r) => r.json()).then((d) => setKey(d.publicKeyHex)).catch(() => setKey('')); }, [c.baseUrl]);
  const base = window.location.origin + c.baseUrl;
  const rows = [
    ['API base URL', <span className="mono">{base}</span>],
    ['Discord client ID', c.discord.clientId ? <span className="mono">{c.discord.clientId}</span> : <Badge>Not set</Badge>],
    ['Discord redirect URI', <span className="mono" style={{ fontSize: 12 }}>{c.discord.redirectUri}</span>],
    ['Store', SITE.store.url ? <span className="mono" style={{ fontSize: 12 }}>{SITE.store.url}</span> : <Badge>Not set</Badge>],
  ];
  return (
    <div className="grid-2">
      <div className="card panel">
        <div className="panel-head"><div><h3>Connection</h3><p>This site and the loader use the same backend and database.</p></div><Badge color="green">Connected</Badge></div>
        <div className="info-list">{rows.map(([k, v]) => <div key={k} className="info-row"><span>{k}</span><b>{v}</b></div>)}</div>
        <div className="field" style={{ marginTop: 20 }}>
          <label>Update public key <span className="hint">ed25519 · 32 bytes hex · embed in the loader</span></label>
          <div className="license-key"><span className="mono" style={{ fontSize: 12.5, wordBreak: 'break-all' }}>{key === null ? 'Loading…' : key || 'unavailable'}</span>{key ? <button className="icon-btn" title="Copy" onClick={() => copy(key)}><Icon name="copy" /></button> : null}</div>
        </div>
        <div className="notice info" style={{ margin: '20px 0 0' }}><Icon name="info" /><div>Signed message: <span className="mono">supplyware-release-v1\n&lt;version&gt;\n&lt;sha256&gt;\n&lt;size&gt;</span>. The loader must verify it before replacing itself. Details are in the README.</div></div>
      </div>
      <div className="card panel">
        <div className="panel-head"><div><h3>Loader API</h3><p>Endpoints the loader calls.</p></div></div>
        <div className="table-wrap"><table className="table" style={{ minWidth: 0 }}><tbody>
          {ENDPOINTS.map(([m, p, d]) => (
            <tr key={m + p}><td style={{ width: 70 }}><span className="mono" style={{ fontWeight: 600, color: m === 'GET' ? 'var(--green)' : 'var(--primary-2)' }}>{m}</span></td><td className="key">{c.baseUrl + p}<small style={{ display: 'block', color: 'var(--text-3)' }}>{d}</small></td></tr>
          ))}
        </tbody></table></div>
      </div>
    </div>
  );
}

/* ---------------- Page ---------------- */
const TITLES = { dashboard: 'Dashboard', generator: 'License Generator', licenses: 'Licenses', users: 'Registered Users', blacklist: 'Blacklist', activity: 'Activity Log', ips: 'IP Tracking', releases: 'Releases & Downloads', integration: 'Loader Integration' };

export default function Admin() {
  const toast = useToast();
  const { hash } = useLocation(); const navigate = useNavigate();
  const [admin, setAdmin] = useState(undefined);
  const [data, setData] = useState({ licenses: [], users: [], blacklist: [], events: [], ips: [], releases: [] });
  const [focus, setFocus] = useState('');
  const view = TITLES[hash.slice(1)] ? hash.slice(1) : 'dashboard';
  const go = (v) => navigate({ hash: v }, { replace: true });

  const refresh = useCallback(async () => {
    try {
      const [licenses, users, blacklist, events, ips, releases] = await Promise.all([
        api.admin.listLicenses(), api.admin.listUsers(), api.admin.listBlacklist(), api.admin.listEvents(), api.admin.listIps(), api.admin.listReleases(),
      ]);
      setData({ licenses, users, blacklist, events, ips, releases });
    } catch (err) { toast('error', 'Could not load data', err.message); }
  }, [toast]);

  useEffect(() => { document.title = `Admin Panel — ${SITE.brand.name}`; api.admin.me().then(setAdmin); }, []);
  useEffect(() => { if (admin) refresh(); }, [admin, refresh]);

  const logout = async () => { await api.admin.logout(); setAdmin(null); navigate({ hash: '' }, { replace: true }); };

  if (admin === undefined) return <div className="page-bg" />;
  if (!admin) return <><div className="page-bg" /><Gate onEnter={setAdmin} /></>;

  const nav = [
    { section: 'Admin' },
    { id: 'dashboard', label: 'Dashboard', icon: 'grid' },
    { id: 'generator', label: 'Generator', icon: 'sparkles' },
    { id: 'licenses', label: 'Licenses', icon: 'key', count: data.licenses.length },
    { id: 'users', label: 'Users', icon: 'users', count: data.users.length },
    { id: 'blacklist', label: 'Blacklist', icon: 'ban', count: data.blacklist.length },
    { section: 'Tracking' },
    { id: 'activity', label: 'Activity Log', icon: 'activity', count: data.events.length },
    { id: 'ips', label: 'IP Tracking', icon: 'globe', count: data.ips.filter((r) => r.flags.length && !r.blacklisted).length || null },
    { section: 'System' },
    { id: 'releases', label: 'Releases', icon: 'download', count: data.releases.length },
    { id: 'integration', label: 'Loader Integration', icon: 'terminal' },
  ];
  const footer = (
    <>
      <div className="avatar">{(admin.username || 'A')[0].toUpperCase()}</div>
      <div className="who"><b>{admin.username || 'admin'}</b><span>Connected</span></div>
      <button className="icon-btn" title="Sign out" onClick={logout}><Icon name="logout" /></button>
    </>
  );
  const track = (ip) => { setFocus(ip); go('activity'); };
  const props = { data, refresh, go, track, focus };
  return (
    <>
      <div className="page-bg" />
      <AppShell nav={nav} view={view} onView={go} crumb="Admin Panel" title={TITLES[view]} footer={footer}>
        <div className="view active" key={view}>
          {view === 'dashboard' && <Dashboard {...props} />}
          {view === 'generator' && <Generator {...props} />}
          {view === 'licenses' && <Licenses {...props} />}
          {view === 'users' && <Users {...props} />}
          {view === 'blacklist' && <Blacklist {...props} />}
          {view === 'activity' && <Activity {...props} />}
          {view === 'ips' && <Ips {...props} />}
          {view === 'releases' && <Releases {...props} />}
          {view === 'integration' && <Integration {...props} />}
        </div>
      </AppShell>
    </>
  );
}
