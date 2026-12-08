import express from 'express';
import { HttpError, bad, forbidden, str, unauthorized, wrap } from '../lib/http.js';
import { burnPasswordTime, signDownloadToken, verifyPassword } from '../lib/security.js';
import { compareVersions, isValidVersion } from '../lib/version.js';
import { guardIp } from './auth.js';

/** HWID is an opaque, stable string produced by the loader (e.g. hex of a hash of hardware identifiers). */
const HWID = /^[A-Za-z0-9:_.-]{8,128}$/;

/**
 * Loader API (used by the native loader, not by the website):
 *   POST /api/loader/auth    { username, password, hwid, version? }  -> { token, expiresAt, username, license }
 *   GET  /api/loader/check   Authorization: Bearer <token>            -> { valid, licenseExpiresAt }
 *   GET  /api/loader/update  Authorization: Bearer <token>  ?channel=stable|beta&current=1.0.0
 */
export function loaderRoutes(c) {
  const { cfg, store, limits, ctxOf } = c;
  const r = express.Router();
  const ttl = cfg.loaderTokenMinutes * 60000;

  const licenseInfo = (userId) => {
    const lic = store.activeLicense(userId);
    return lic ? { expiresAt: lic.expires_at ?? null } : null;
  };

  r.post('/auth', wrap(async (req, res) => {
    const ctx = ctxOf(req);
    guardIp(store, ctx, null);
    if (limits.login.isLimited(ctx.ip)) throw new HttpError(429, 'Too many failed attempts. Please try again in a few minutes.');
    const username = str(req.body, 'username', { max: 40 });
    const password = str(req.body, 'password', { max: 200, trim: false });
    const hwid = str(req.body, 'hwid', { max: 128 });
    const version = str(req.body, 'version', { max: 32 });
    if (!HWID.test(hwid)) throw bad('Invalid hardware ID.');

    const user = store.userByName(username);
    const ok = user ? await verifyPassword(password, user.pass_hash) : (await burnPasswordTime(password), false);
    if (!ok) { limits.login.hit(ctx.ip); store.logEvent('login_failed', ctx, { user, username, meta: 'loader' }); throw unauthorized('Invalid username or password.'); }

    const meta = version && isValidVersion(version) ? `loader ${version}` : 'loader';
    const blocked = store.userBlockReason(user, ctx.ip) || (store.isBlacklisted('hwid', hwid) ? 'This hardware has been blocked.' : null);
    if (blocked) { store.logEvent('blocked', ctx, { user, meta: 'loader: blacklisted' }); throw forbidden(blocked); }
    if (!store.activeLicense(user.id)) { store.logEvent('login_failed', ctx, { user, meta: 'loader: no active license' }); throw forbidden('No active license on this account.'); }

    // First start binds the license to this PC; afterwards it must match.
    store.tx(() => {
      const fresh = store.userById(user.id);
      if (!fresh.hwid) {
        const other = store.sql('SELECT 1 FROM users WHERE hwid = ? AND id <> ?').get(hwid, user.id);
        if (other) throw forbidden('This hardware is already linked to another account.');
        store.sql('UPDATE users SET hwid = ? WHERE id = ?').run(hwid, user.id);
        store.logEvent('login', ctx, { user, meta: `${meta} · HWID bound` });
      } else if (fresh.hwid !== hwid) {
        store.logEvent('login_failed', ctx, { user, meta: 'loader: HWID mismatch' });
        throw forbidden('HWID mismatch. Reset your HWID in the customer panel, then sign in again.');
      } else {
        store.logEvent('login', ctx, { user, meta });
      }
    });
    limits.login.reset(ctx.ip);
    store.sql('UPDATE users SET last_login = ?, last_ip = ? WHERE id = ?').run(Date.now(), ctx.ip, user.id);
    const { token, expiresAt } = store.createSession('loader', user.id, ttl, ctx.ip);
    res.json({ token, expiresAt, username: user.username, license: licenseInfo(user.id) });
  }));

  /* ---------------- everything below needs a loader token ---------------- */
  const requireLoader = (req, res, next) => {
    const m = /^Bearer ([A-Za-z0-9_-]{20,200})$/.exec(req.get('authorization') || '');
    const sess = m && store.findSession('loader', m[1]);
    const user = sess && store.userById(sess.subject);
    if (!user) return next(unauthorized('Loader session expired. Sign in again.'));
    const ctx = ctxOf(req);
    const reason = store.userBlockReason(user, ctx.ip);
    if (reason) return next(forbidden(reason));
    const lic = licenseInfo(user.id);
    if (!lic) return next(forbidden('No active license on this account.'));
    req.loaderUser = user; req.license = lic;
    next();
  };

  r.get('/check', requireLoader, (req, res) => res.json({ valid: true, username: req.loaderUser.username, licenseExpiresAt: req.license.expiresAt }));

  r.get('/update', requireLoader, wrap(async (req, res) => {
    const channel = String(req.query.channel || 'stable');
    const current = String(req.query.current || '');
    if (!['stable', 'beta'].includes(channel)) throw bad('Channel must be stable or beta.');
    if (current && !isValidVersion(current)) throw bad('Invalid version.');
    // Only releases with sha256 + exact size + signature are offered; the loader verifies them before replacing itself.
    const rel = store.latestRelease(channel, { signedOnly: true });
    if (!rel) return res.json({ updateAvailable: false, current: current || null, latest: null });
    const latest = { version: rel.version, channel: rel.channel, size: rel.size_bytes, sha256: rel.sha256, signature: rel.signature, notes: rel.notes || '', createdAt: rel.created_at, fileName: rel.file_name };
    if (current && compareVersions(rel.version, current) <= 0) return res.json({ updateAvailable: false, current, latest });

    let url = rel.url;
    if (rel.stored_file) {
      const expiresAt = Date.now() + cfg.downloadLinkSeconds * 1000;
      const token = signDownloadToken(store.downloadSecret, { releaseId: rel.id, userId: req.loaderUser.id, expiresAt });
      const base = cfg.publicUrl || `${req.protocol}://${req.get('host')}`;
      url = `${base}/dl/${token}`;
      latest.urlExpiresAt = expiresAt;
    }
    store.logEvent('download', ctxOf(req), { user: req.loaderUser, meta: `${rel.version} (update)` });
    res.json({ updateAvailable: true, current: current || null, latest: { ...latest, url } });
  }));

  return r;
}
