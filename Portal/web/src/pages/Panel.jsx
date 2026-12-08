import { useEffect, useRef, useState } from 'react';
import { Link, useLocation, useNavigate } from 'react-router-dom';
import Icon from '../lib/Icon.jsx';
import { SITE } from '../config.js';
import { EVENT_TYPES, api, discordOAuth, shortUA } from '../lib/api.js';
import AppShell from '../components/AppShell.jsx';
import { Badge, Btn, Logo, fmtDate, fmtDateTime, useCopy, useModal, useToast } from '../components/ui.jsx';

const DAY = 86400000;

/* ================================================================
   AUTH (sign in / create account)
   ================================================================ */
function PasswordInput({ id, value, onChange, autoComplete, placeholder }) {
  const [show, setShow] = useState(false);
  return (
    <div className="input-wrap">
      <Icon name="lock" />
      <input className="input" id={id} type={show ? 'text' : 'password'} value={value} onChange={onChange} autoComplete={autoComplete} placeholder={placeholder} />
      <button type="button" className="pw-toggle" aria-label="Show password" onClick={() => setShow((s) => !s)}><Icon name={show ? 'eyeOff' : 'eye'} /></button>
    </div>
  );
}

function strength(v) {
  let s = 0;
  if (v.length >= 8) s++; if (v.length >= 12) s++;
  if (/[A-Z]/.test(v) && /[a-z]/.test(v)) s++;
  if (/\d/.test(v) && /[^A-Za-z0-9]/.test(v)) s++;
  return s;
}

function AuthVisual() {
  return (
    <aside className="auth-visual">
      <div className="auth-bg" />
      <div className="snow" />
      <img className="auth-mark" src="/logo-mark.svg" alt="" />
      <Logo />
      <div>
        <span className="eyebrow">Customer Panel</span>
        <h2>Your licenses, your account — <span className="accent">all in one place.</span></h2>
        <p>Manage licenses, reset your HWID and connect Discord for exclusive roles and priority support.</p>
        <div className="auth-points">
          <div><Icon name="shield" />Secure account with license-based registration</div>
          <div><Icon name="discord" />One-click Discord linking via OAuth2</div>
          <div><Icon name="refresh" />Self-service HWID reset & license overview</div>
        </div>
      </div>
      <small className="muted">© {SITE.brand.name}</small>
    </aside>
  );
}

function Auth({ onAuthed }) {
  const toast = useToast();
  const { hash, search } = useLocation();
  // The store redirects here as /panel?license=KEY; only a plausible key shape is accepted
  const fromStore = new URLSearchParams(search).get('license') || '';
  const prefill = /^[A-Za-z0-9-]{4,40}$/.test(fromStore) ? fromStore.toUpperCase() : '';
  const [tab, setTab] = useState(hash === '#register' || prefill ? 1 : 0);
  const [busy, setBusy] = useState(false);
  const [f, setF] = useState({ username: '', password: '', license: prefill, tos: false });
  const set = (k) => (e) => { const v = e.target.type === 'checkbox' ? e.target.checked : e.target.value; setF((p) => ({ ...p, [k]: v })); };
  const score = strength(f.password);
  const colors = ['#f87171', '#fbbf24', '#60a5fa', '#34d399'];

  const submit = async (e) => {
    e.preventDefault();
    if (!f.username || !f.password) return toast('error', 'Missing fields', 'Please enter username and password.');
    if (tab === 1) {
      if (!f.license) return toast('error', 'Missing license', 'A license key is required to create an account.');
      if (!f.tos) return toast('error', 'Please accept the terms', 'You must agree to the Terms of Service and Privacy Policy.');
    }
    setBusy(true);
    try {
      const u = tab === 1
        ? await api.auth.register({ username: f.username.trim(), password: f.password, license: f.license.trim() })
        : await api.auth.login({ username: f.username.trim(), password: f.password });
      toast('success', tab === 1 ? 'Account created' : 'Signed in', tab === 1 ? 'Your license has been activated.' : `Welcome back, ${u.username}!`);
      onAuthed(u);
    } catch (err) { toast('error', tab === 1 ? 'Registration failed' : 'Sign in failed', err.message); }
    finally { setBusy(false); }
  };

  return (
    <div className="auth-shell">
      <AuthVisual />
      <main className="auth-panel">
        <div className="auth-card">
          <div style={{ marginBottom: 28 }}><Link to="/" className="btn btn-subtle btn-sm"><Icon name="home" /> Back to website</Link></div>
          <h1 key={`h${tab}`} className="swap">{tab ? 'Create account' : 'Welcome back'}</h1>
          <p key={`p${tab}`} className="swap">{tab ? 'Register with the license key you received.' : 'Sign in to access your customer panel.'}</p>
          <div className="tabs" data-active={tab}>
            <span className="ind" />
            <button type="button" className={tab === 0 ? 'active' : ''} onClick={() => setTab(0)}>Sign in</button>
            <button type="button" className={tab === 1 ? 'active' : ''} onClick={() => setTab(1)}>Create account</button>
          </div>
          <form className="form-pane active" key={tab} onSubmit={submit} noValidate>
            <div className="field">
              <label htmlFor="a-user">Username</label>
              <div className="input-wrap"><Icon name="user" /><input className="input" id="a-user" value={f.username} onChange={set('username')} autoComplete="username" placeholder={tab ? '3–20 characters' : 'Your username'} maxLength={20} /></div>
            </div>
            <div className="field">
              <label htmlFor="a-pass">Password {tab === 1 && f.password && <span className="hint">{['Weak', 'Fair', 'Good', 'Strong'][Math.max(0, score - 1)]}</span>}</label>
              <PasswordInput id="a-pass" value={f.password} onChange={set('password')} autoComplete={tab ? 'new-password' : 'current-password'} placeholder={tab ? 'Min. 8 characters' : '••••••••'} />
              {tab === 1 && <div className="pw-meter">{[0, 1, 2, 3].map((i) => <i key={i} style={{ background: i < score ? colors[score - 1] : undefined }} />)}</div>}
            </div>
            {tab === 1 && (
              <>
                <div className="field">
                  <label htmlFor="a-lic">License key</label>
                  <div className="input-wrap"><Icon name="key" /><input className="input mono" id="a-lic" value={f.license} onChange={(e) => { const v = e.target.value.toUpperCase().replace(/[^A-Z0-9-]/g, ''); setF((p) => ({ ...p, license: v })); }} placeholder="XXXX-XXXX-XXXX" autoComplete="off" spellCheck={false} /></div>
                </div>
                <label className="check" style={{ marginBottom: 20 }}>
                  <input type="checkbox" checked={f.tos} onChange={set('tos')} />
                  <span>I agree to the <Link to="/terms" target="_blank">Terms of Service</Link> and <Link to="/privacy" target="_blank">Privacy Policy</Link>.</span>
                </label>
              </>
            )}
            <Btn type="submit" className="btn-primary btn-lg btn-block" loading={busy}>{tab ? 'Create account' : 'Sign in'} <Icon name="arrow" /></Btn>
          </form>
        </div>
      </main>
    </div>
  );
}

/* ================================================================
   DASHBOARD
   ================================================================ */
function licState(l) {
  if (l.status === 'revoked') return ['red', 'Revoked'];
  if (l.status === 'unused') return ['gray', 'Unused'];
  if (l.expiresAt && l.expiresAt < Date.now()) return ['amber', 'Expired'];
  return ['green', 'Active'];
}
const durLabel = (d) => (d ? `${d} day${d > 1 ? 's' : ''}` : 'Lifetime');

function Kpi({ label, icon, value, sub, valueStyle }) {
  return (
    <div className="card kpi">
      <div className="k-top">{label}<span className="k-icon"><Icon name={icon} /></span></div>
      <b style={valueStyle}>{value}</b><small>{sub}</small>
    </div>
  );
}

function Overview({ user, go }) {
  const copy = useCopy();
  const lic = user.licenses || [];
  const active = lic.filter((l) => licState(l)[1] === 'Active').sort((a, b) => (b.activatedAt || 0) - (a.activatedAt || 0));
  const primary = active[0] || lic[0];
  const [w, setW] = useState(0);
  const total = primary && primary.durationDays ? primary.durationDays * DAY : 0;
  const pct = primary ? (total ? Math.max(0, Math.min(100, ((primary.expiresAt - Date.now()) / total) * 100)) : 100) : 0;
  useEffect(() => { const id = setTimeout(() => setW(pct), 80); return () => clearTimeout(id); }, [pct]);
  const days = primary ? (primary.expiresAt ? Math.max(0, Math.ceil((primary.expiresAt - Date.now()) / DAY)) : '∞') : '—';
  const small = { fontSize: 22, marginTop: 20 };
  return (
    <>
      <div className="welcome">
        <img className="w-mark" src="/logo-mark.svg" alt="" />
        <span className="eyebrow">Dashboard</span>
        <h2>Welcome back, <span className="accent">{user.username}</span></h2>
        <p>Here is a quick look at your account.</p>
        <div className="w-actions">
          <button className="btn btn-primary" onClick={() => go('downloads')}><Icon name="download" /> Download loader</button>
          <button className="btn btn-ghost" onClick={() => go('licenses')}><Icon name="key" /> Redeem license</button>
        </div>
      </div>
      <div className="grid-4">
        <Kpi label="Active licenses" icon="key" value={active.length} sub={`${lic.length} total`} />
        <Kpi label="Days remaining" icon="clock" value={days} sub={primary ? (primary.expiresAt ? 'until ' + fmtDate(primary.expiresAt) : 'Lifetime') : 'No license'} />
        <Kpi label="Discord" icon="discord" value={user.discord ? 'Linked' : 'Not linked'} valueStyle={{ ...small, color: user.discord ? 'var(--green)' : 'var(--text-3)' }}
          sub={user.discord ? '@' + user.discord.username : <a href="#discord" onClick={(e) => { e.preventDefault(); go('discord'); }}>Connect now →</a>} />
        <Kpi label="HWID" icon="cpu" value={user.hwid ? 'Bound' : 'Not bound'} valueStyle={{ ...small, color: user.hwid ? 'var(--text)' : 'var(--text-3)' }} sub={user.hwid ? 'Locked to your PC' : 'Binds on first loader login'} />
      </div>
      <div className="grid-2">
        <div className="card panel">
          <div className="panel-head"><div><h3>Primary license</h3><p>Your most recent active license</p></div>{primary && <Badge color={licState(primary)[0]}>{licState(primary)[1]}</Badge>}</div>
          {primary ? (
            <>
              <div className="license-key" style={{ marginBottom: 20 }}><span>{primary.key}</span><button className="icon-btn" title="Copy" onClick={() => copy(primary.key)}><Icon name="copy" /></button></div>
              <div className="info-list" style={{ marginBottom: 18 }}>
                <div className="info-row"><span>Duration</span><b>{durLabel(primary.durationDays)}</b></div>
                <div className="info-row"><span>Expires</span><b>{primary.expiresAt ? fmtDateTime(primary.expiresAt) : 'Lifetime'}</b></div>
              </div>
              <div style={{ display: 'flex', justifyContent: 'space-between', fontSize: 13, color: 'var(--text-3)', marginBottom: 8 }}><span>Time remaining</span><span>{pct.toFixed(0)}%</span></div>
              <div className="progress"><i style={{ width: w + '%' }} /></div>
            </>
          ) : (
            <div className="empty"><Icon name="key" />No license yet. <a href="#licenses" style={{ color: 'var(--primary-2)' }} onClick={(e) => { e.preventDefault(); go('licenses'); }}>Redeem one →</a></div>
          )}
        </div>
        <div className="card panel">
          <div className="panel-head"><div><h3>Account details</h3><p>Information about your account</p></div></div>
          <div className="info-list">
            <div className="info-row"><span>Username</span><b>{user.username}</b></div>
            <div className="info-row"><span>Member since</span><b>{fmtDate(user.createdAt)}</b></div>
            <div className="info-row"><span>Last login</span><b>{fmtDateTime(user.lastLogin)}</b></div>
            <div className="info-row"><span>Discord</span><b>{user.discord ? <Badge color="blue">@{user.discord.username}</Badge> : <Badge>Not linked</Badge>}</b></div>
            <div className="info-row"><span>Account ID</span><b className="mono" style={{ fontSize: 12.5 }}>{String(user.id).slice(0, 18)}</b></div>
          </div>
        </div>
      </div>
    </>
  );
}

function Licenses({ user, setUser }) {
  const toast = useToast(); const copy = useCopy();
  const [key, setKey] = useState(''); const [busy, setBusy] = useState(false);
  const redeem = async (e) => {
    e.preventDefault(); setBusy(true);
    try { setUser(await api.auth.redeemLicense({ license: key })); setKey(''); toast('success', 'License redeemed', 'The license has been added to your account.'); }
    catch (err) { toast('error', 'Could not redeem', err.message); }
    finally { setBusy(false); }
  };
  const lic = user.licenses || [];
  return (
    <>
      <div className="card panel">
        <div className="panel-head"><div><h3>Redeem a license</h3><p>Add another license key to your account.</p></div></div>
        <form onSubmit={redeem} style={{ display: 'flex', gap: 12, flexWrap: 'wrap' }}>
          <div className="input-wrap" style={{ flex: 1, minWidth: 240 }}><Icon name="key" /><input className="input mono" value={key} onChange={(e) => setKey(e.target.value.toUpperCase())} placeholder="XXXX-XXXX-XXXX" autoComplete="off" /></div>
          <Btn type="submit" className="btn-primary" loading={busy}><Icon name="plus" /> Redeem</Btn>
        </form>
      </div>
      <div className="card panel">
        <div className="panel-head"><div><h3>Your licenses</h3><p>All licenses linked to your account.</p></div></div>
        <div className="table-wrap"><table className="table">
          <thead><tr><th>License key</th><th>Duration</th><th>Status</th><th>Activated</th><th>Expires</th><th /></tr></thead>
          <tbody>
            {lic.length ? lic.map((l) => (
              <tr key={l.key}>
                <td className="key">{l.key}</td><td>{durLabel(l.durationDays)}</td><td><Badge color={licState(l)[0]}>{licState(l)[1]}</Badge></td>
                <td>{fmtDate(l.activatedAt)}</td><td>{l.expiresAt ? fmtDate(l.expiresAt) : 'Lifetime'}</td>
                <td><div className="row-actions"><button className="icon-btn" title="Copy" onClick={() => copy(l.key)}><Icon name="copy" /></button></div></td>
              </tr>
            )) : <tr><td colSpan={6}><div className="empty"><Icon name="key" />No licenses yet.</div></td></tr>}
          </tbody>
        </table></div>
      </div>
    </>
  );
}

function Discord({ user, setUser }) {
  const toast = useToast(); const modal = useModal();
  const [busy, setBusy] = useState(false);
  const d = user.discord;
  const avatar = d && d.avatar ? `https://cdn.discordapp.com/avatars/${encodeURIComponent(d.id)}/${encodeURIComponent(d.avatar)}.png?size=128` : null;
  const link = async () => {
    if (!discordOAuth.configured) { toast('error', 'Discord linking unavailable', 'Discord is not set up on this server yet.'); return; }
    setBusy(true);
    window.location.href = discordOAuth.authorizeUrl();
  };
  const unlink = async () => {
    if (!(await modal({ title: 'Unlink Discord?', text: 'You will lose your customer role on our Discord server until you link again.', confirm: 'Unlink', danger: true }))) return;
    try { setUser(await api.discord.unlink()); toast('info', 'Discord unlinked'); } catch (err) { toast('error', 'Error', err.message); }
  };
  return (
    <div className="grid-2">
      <div className="card panel">
        <div className="panel-head"><div><h3>Discord connection</h3><p>Link your Discord account via OAuth2.</p></div>{d ? <Badge color="green">Connected</Badge> : <Badge>Not connected</Badge>}</div>
        <div className={`connect-flow ${d ? 'linked' : ''}`}>
          <div className="node"><img src="/logo-mark.svg" alt="" /></div>
          <div className="wire" />
          <div className="node" style={{ background: '#5865f2', borderColor: '#5865f2', color: '#fff' }}><Icon name="discord" /></div>
        </div>
        <div className="discord-state">
          {d ? (
            <>
              <div className="discord-logo">{avatar ? <img src={avatar} alt="" /> : <Icon name="discord" />}</div>
              <div className="meta"><b>{d.globalName || d.username}</b><span>@{d.username} · ID {d.id}</span>{d.linkedAt && <span style={{ display: 'block' }}>Linked {fmtDate(d.linkedAt)}</span>}</div>
            </>
          ) : (
            <>
              <div className="discord-logo" style={{ background: '#1f1f26' }}><Icon name="discord" /></div>
              <div className="meta"><b>No Discord account linked</b><span>Connect your account to unlock customer roles and priority support.</span></div>
            </>
          )}
        </div>
        {d ? <button className="btn btn-danger" onClick={unlink}><Icon name="unlink" /> Unlink Discord</button> : (
          <>
            <Btn className="btn-discord btn-lg" loading={busy} onClick={link}><Icon name="discord" /> Connect with Discord</Btn>
          </>
        )}
      </div>
      <div className="card panel">
        <div className="panel-head"><div><h3>Why link Discord?</h3><p>Benefits for verified customers.</p></div></div>
        <ul className="perm-list">
          {['Automatic customer role on our Discord server', 'Access to private update & status channels', 'Priority support — we verify you instantly', 'Exclusive giveaways and early access'].map((t) => <li key={t}><Icon name="checkCircle" />{t}</li>)}
        </ul>
        <div className="notice info" style={{ margin: 0 }}><Icon name="info" /><div>We only request the <b className="mono">identify</b> scope: your Discord ID, username and avatar. We never see your password or e-mail. You can unlink at any time.</div></div>
      </div>
    </div>
  );
}

function Security({ user, setUser, onLogout }) {
  const toast = useToast(); const modal = useModal();
  const [pw, setPw] = useState({ current: '', next: '', confirm: '' }); const [busy, setBusy] = useState(false);
  const change = async (e) => {
    e.preventDefault();
    if (pw.next !== pw.confirm) return toast('error', 'Passwords do not match');
    setBusy(true);
    try { await api.auth.changePassword({ current: pw.current, next: pw.next }); setPw({ current: '', next: '', confirm: '' }); toast('success', 'Password updated'); }
    catch (err) { toast('error', 'Could not update password', err.message); }
    finally { setBusy(false); }
  };
  const resetHwid = async () => {
    if (!(await modal({ title: 'Reset HWID?', text: 'Your license will be re-bound to the next machine you sign in from with the loader.', confirm: 'Reset HWID' }))) return;
    try { setUser(await api.auth.resetHwid()); toast('success', 'HWID reset', 'Sign in with the loader on your new machine.'); } catch (err) { toast('error', 'Reset failed', err.message); }
  };
  const inp = (k, ac) => <input className="input" type="password" value={pw[k]} onChange={(e) => { const v = e.target.value; setPw((p) => ({ ...p, [k]: v })); }} autoComplete={ac} />;
  return (
    <>
    <div className="grid-2">
      <div className="card panel">
        <div className="panel-head"><div><h3>Change password</h3><p>Use a strong, unique password.</p></div></div>
        <form onSubmit={change} noValidate>
          <div className="field"><label>Current password</label>{inp('current', 'current-password')}</div>
          <div className="field"><label>New password</label>{inp('next', 'new-password')}</div>
          <div className="field"><label>Confirm new password</label>{inp('confirm', 'new-password')}</div>
          <Btn type="submit" className="btn-primary" loading={busy}>Update password</Btn>
        </form>
      </div>
      <div style={{ display: 'grid', gap: 22, alignContent: 'start' }}>
        <div className="card panel">
          <div className="panel-head"><div><h3>Hardware ID</h3><p>Your license is bound to one machine.</p></div>{user.hwid ? <Badge color="green">Bound</Badge> : <Badge>Unbound</Badge>}</div>
          <div className="license-key" style={{ marginBottom: 18 }}><span>{user.hwid || 'Not bound yet'}</span></div>
          <button className="btn btn-ghost" disabled={!user.hwid} onClick={resetHwid}><Icon name="refresh" /> Reset HWID</button>
        </div>
        <div className="card panel">
          <div className="panel-head"><div><h3>Session</h3><p>Sign out of the customer panel on this device.</p></div></div>
          <button className="btn btn-danger" onClick={onLogout}><Icon name="logout" /> Sign out</button>
        </div>
      </div>
    </div>
    <SignIns />
    </>
  );
}


function hasActive(user) {
  return (user.licenses || []).some((l) => licState(l)[1] === 'Active');
}

function Downloads({ user, go }) {
  const toast = useToast(); const copy = useCopy();
  const [releases, setReleases] = useState(null); const [busy, setBusy] = useState(false);
  useEffect(() => { api.account.releases().then(setReleases).catch((e) => { setReleases([]); toast('error', 'Could not load releases', e.message); }); }, [toast]);
  const latest = releases && releases[0];
  const active = hasActive(user);
  const L = SITE.loader;
  const download = async () => {
    setBusy(true);
    try { const { url } = await api.account.download(); window.location.href = url; toast('success', 'Download started'); }
    catch (err) { toast('error', 'Download not available', err.message, 6000); }
    finally { setBusy(false); }
  };
  return (
    <>
      <div className="card panel dl-hero">
        <div className="dl-file">
          <div className="dl-icon"><Icon name="download" /></div>
          <div>
            <span className="eyebrow">Loader</span>
            <h2>{latest ? (latest.fileName || 'Loader') : 'Loader'}</h2>
            <div className="dl-meta">
              {latest ? <>
                <span>Version <b>{latest.version}</b></span>
                <span>Released <b>{fmtDate(latest.createdAt)}</b></span>
                {latest.size && <span>Size <b>{latest.size}</b></span>}
                <Badge color={latest.channel === 'beta' ? 'amber' : 'green'}>{latest.channel === 'beta' ? 'Beta' : 'Stable'}</Badge>
              </> : <span>{releases ? 'No release published yet' : 'Loading…'}</span>}
            </div>
          </div>
        </div>
        <div className="dl-action">
          <Btn className="btn-primary btn-lg" loading={busy} disabled={!active || !latest || !latest.hasFile} onClick={download}><Icon name="download" /> Download</Btn>
          {!active && <small>An active license is required. <a href="#licenses" onClick={(e) => { e.preventDefault(); go('licenses'); }}>Redeem one →</a></small>}
          {active && latest && !latest.hasFile && <small>No file attached to this release yet.</small>}
        </div>
      </div>
      {latest && latest.sha256 && (
        <div className="card panel">
          <div className="panel-head"><div><h3>Checksum</h3><p>Compare with <span className="mono">Get-FileHash .\{latest.fileName || 'loader.exe'}</span> in PowerShell.</p></div></div>
          <div className="license-key"><span style={{ fontSize: 12.5, wordBreak: 'break-all' }}>SHA-256 · {latest.sha256}</span><button className="icon-btn" title="Copy" onClick={() => copy(latest.sha256)}><Icon name="copy" /></button></div>
        </div>
      )}
      <div className="grid-2">
        <div className="card panel">
          <div className="panel-head"><div><h3>Setup guide</h3><p>From download to first start.</p></div></div>
          <ol className="steps">{L.setup.map(([t, d], i) => <li key={t}><span>{i + 1}</span><div><b>{t}</b><p>{d}</p></div></li>)}</ol>
        </div>
        <div style={{ display: 'grid', gap: 22, alignContent: 'start' }}>
          <div className="card panel">
            <div className="panel-head"><div><h3>System requirements</h3><p>Check these before you start.</p></div></div>
            <div className="info-list">{L.requirements.map(([k, v]) => <div key={k} className="info-row"><span>{k}</span><b>{v}</b></div>)}</div>
          </div>
          <div className="card panel">
            <div className="panel-head"><div><h3>Status</h3><p>Your access at a glance.</p></div></div>
            <div className="info-list">
              <div className="info-row"><span>License</span><b>{active ? <Badge color="green">Active</Badge> : <Badge color="red">No active license</Badge>}</b></div>
              <div className="info-row"><span>HWID</span><b>{user.hwid ? <Badge color="green">Bound</Badge> : <Badge>Binds on first start</Badge>}</b></div>
              <div className="info-row"><span>Support</span><b><a href={SITE.brand.discordInvite} target="_blank" rel="noopener noreferrer" style={{ color: 'var(--primary-2)' }}>Discord tickets →</a></b></div>
            </div>
          </div>
        </div>
      </div>
      <div className="grid-2">
        <div className="card panel">
          <div className="panel-head"><div><h3>Changelog</h3><p>What changed in recent versions.</p></div></div>
          {releases && releases.length ? (
            <div className="changelog">
              {releases.slice(0, 6).map((r) => (
                <div key={r.id} className="cl-item">
                  <div className="cl-head"><b>v{r.version}</b>{r.channel === 'beta' && <Badge color="amber">Beta</Badge>}<span>{fmtDate(r.createdAt)}</span></div>
                  <ul>{(r.notes || 'No notes.').split('\n').filter(Boolean).map((n, i) => <li key={i}>{n.replace(/^[-•*]\s*/, '')}</li>)}</ul>
                </div>
              ))}
            </div>
          ) : <div className="empty"><Icon name="clock" />No releases yet.</div>}
        </div>
        <div className="card panel">
          <div className="panel-head"><div><h3>Troubleshooting</h3><p>Quick fixes for common problems.</p></div></div>
          <div className="help-list">{L.help.map(([q, a]) => <details key={q}><summary>{q}<Icon name="plus" /></summary><p>{a}</p></details>)}</div>
        </div>
      </div>
    </>
  );
}

function SignIns() {
  const [ev, setEv] = useState(null);
  useEffect(() => { api.account.activity().then(setEv).catch(() => setEv([])); }, []);
  return (
    <div className="card panel">
      <div className="panel-head"><div><h3>Recent activity</h3><p>Sign-ins and security events on your account. Don’t recognise something? Change your password.</p></div></div>
      <div className="table-wrap"><table className="table">
        <thead><tr><th>Event</th><th>IP address</th><th>Device</th><th>Time</th></tr></thead>
        <tbody>
          {ev && ev.length ? ev.map((e) => {
            const [c, l] = EVENT_TYPES[e.type] || ['gray', e.type];
            return <tr key={e.id}><td><Badge color={c}>{l}</Badge></td><td className="mono" style={{ fontSize: 12.5 }}>{e.ip || '—'}</td><td>{shortUA(e.ua)}</td><td>{fmtDateTime(e.createdAt)}</td></tr>;
          }) : <tr><td colSpan={4}><div className="empty"><Icon name="activity" />{ev ? 'No activity yet.' : 'Loading…'}</div></td></tr>}
        </tbody>
      </table></div>
    </div>
  );
}

const VIEWS = { overview: 'Overview', licenses: 'Licenses', downloads: 'Downloads', discord: 'Discord', security: 'Security' };

function Dashboard({ user, setUser, onLogout }) {
  const { hash } = useLocation(); const navigate = useNavigate();
  const view = VIEWS[hash.slice(1)] ? hash.slice(1) : 'overview';
  const go = (v) => navigate({ hash: v }, { replace: true });
  const nav = [
    { section: 'Account' },
    { id: 'overview', label: 'Overview', icon: 'grid' },
    { id: 'licenses', label: 'Licenses', icon: 'key', count: (user.licenses || []).length },
    { id: 'downloads', label: 'Downloads', icon: 'download' },
    { id: 'discord', label: 'Discord', icon: 'discord' },
    { id: 'security', label: 'Security', icon: 'settings' },
    { section: 'Resources' },
    { href: SITE.brand.discordInvite, label: 'Support', icon: 'headset', external: true },
  ];
  const d = user.discord;
  const footer = (
    <>
      <div className="avatar">{d && d.avatar ? <img src={`https://cdn.discordapp.com/avatars/${encodeURIComponent(d.id)}/${encodeURIComponent(d.avatar)}.png?size=64`} alt="" /> : user.username[0].toUpperCase()}</div>
      <div className="who"><b>{user.username}</b><span>Customer</span></div>
      <button className="icon-btn" title="Sign out" onClick={onLogout}><Icon name="logout" /></button>
    </>
  );
  return (
    <AppShell nav={nav} view={view} onView={go} crumb="Customer Panel" title={VIEWS[view]} footer={footer}>
      <div className="view active" key={view}>
        {view === 'overview' && <Overview user={user} go={go} />}
        {view === 'licenses' && <Licenses user={user} setUser={setUser} />}
        {view === 'downloads' && <Downloads user={user} go={go} />}
        {view === 'discord' && <Discord user={user} setUser={setUser} />}
        {view === 'security' && <Security user={user} setUser={setUser} onLogout={onLogout} />}
      </div>
    </AppShell>
  );
}

/* ================================================================
   PAGE
   ================================================================ */
export default function Panel() {
  const toast = useToast(); const navigate = useNavigate();
  const [user, setUser] = useState(undefined); // undefined = loading
  useEffect(() => {
    document.title = `Customer Panel — ${SITE.brand.name}`;
    (async () => {
      const cb = discordOAuth.readCallback();
      const me = await api.auth.me();
      setUser(me);
      if (!cb) return;
      if (!me) return toast('error', 'Please sign in first', 'Sign in, then connect Discord again.');
      navigate({ hash: 'discord' }, { replace: true });
      if (cb.error) return toast('error', 'Discord linking failed', cb.error);
      try { setUser(await api.discord.exchange({ code: cb.code, state: cb.state })); toast('success', 'Discord linked'); }
      catch (err) { toast('error', 'Discord linking failed', err.message, 7000); }
    })();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);
  const logout = async () => { await api.auth.logout(); setUser(null); toast('info', 'Signed out'); navigate({ hash: '' }, { replace: true }); };

  if (user === undefined) return <div className="page-bg" />;
  return (
    <>
      <div className="page-bg" />
      <div key={user ? 'dashboard' : 'auth'} className="page-enter">
        {user
          ? <Dashboard user={user} setUser={setUser} onLogout={logout} />
          : <Auth onAuthed={(u) => { setUser(u); navigate({ hash: 'overview' }, { replace: true }); }} />}
      </div>
    </>
  );
}
