import express from 'express';
import { HttpError, bad, forbidden, notFound, str, wrap } from '../lib/http.js';
import { hashPassword, signDownloadToken, verifyPassword } from '../lib/security.js';
import { guardIp, validatePassword } from './auth.js';

export function accountRoutes(c) {
  const { cfg, store, limits, ctxOf, requireUser } = c;
  const r = express.Router();
  r.use(requireUser);

  r.post('/password', wrap(async (req, res) => {
    const ctx = ctxOf(req);
    if (limits.login.isLimited(ctx.ip)) throw new HttpError(429, 'Too many failed attempts. Please try again in a few minutes.');
    const current = str(req.body, 'current', { max: 200, trim: false });
    const next = str(req.body, 'next', { max: 200, trim: false });
    if (!(await verifyPassword(current, req.user.pass_hash))) { limits.login.hit(ctx.ip); throw bad('Current password is incorrect.'); }
    validatePassword(next);
    const hash = await hashPassword(next);
    store.tx(() => {
      store.sql('UPDATE users SET pass_hash = ? WHERE id = ?').run(hash, req.user.id);
      // Sign out everything else: other browsers and any loader tokens.
      store.deleteSessionsFor(req.user.id, ['web'], req.sessionToken);
      store.deleteSessionsFor(req.user.id, ['loader']);
      store.logEvent('password_change', ctx, { user: req.user });
    });
    res.json({ ok: true });
  }));

  r.post('/licenses', wrap(async (req, res) => {
    const ctx = ctxOf(req);
    guardIp(store, ctx, req.user.username);
    if (!limits.register.hit(`lic:${req.user.id}`)) throw new HttpError(429, 'Too many attempts. Please try again later.');
    const license = str(req.body, 'license', { max: 80 });
    store.tx(() => {
      const lic = store.findRedeemable(license);
      store.activate(lic.key, req.user.id);
      store.logEvent('license_redeem', ctx, { user: req.user, meta: lic.key });
    });
    res.json(store.toUser(store.userById(req.user.id)));
  }));

  r.post('/hwid-reset', wrap(async (req, res) => {
    const ctx = ctxOf(req);
    const u = req.user;
    if (!u.hwid) throw bad('No hardware ID is bound to your account yet.');
    const waitMs = cfg.hwidResetCooldownHours * 3600000 - (Date.now() - (u.hwid_reset_at || 0));
    if (u.hwid_reset_at && waitMs > 0) {
      const h = Math.ceil(waitMs / 3600000);
      throw new HttpError(429, `You can reset your HWID again in about ${h} hour${h === 1 ? '' : 's'}.`);
    }
    store.tx(() => {
      store.sql('UPDATE users SET hwid = NULL, hwid_reset_at = ? WHERE id = ?').run(Date.now(), u.id);
      store.deleteSessionsFor(u.id, ['loader']);
      store.logEvent('hwid_reset', ctx, { user: u });
    });
    res.json(store.toUser(store.userById(u.id)));
  }));

  r.get('/activity', (req, res) => {
    const rows = store.sql('SELECT * FROM events WHERE user_id = ? ORDER BY created_at DESC LIMIT 25').all(req.user.id);
    res.json(rows.map(store.toEvent));
  });

  /** Returns a short-lived signed link (or the external URL of a release that is not hosted here). */
  r.post('/download', wrap(async (req, res) => {
    const ctx = ctxOf(req);
    const u = req.user;
    guardIp(store, ctx, u.username);
    const reason = store.userBlockReason(u, ctx.ip);
    if (reason) { store.logEvent('blocked', ctx, { user: u, meta: 'Download blocked' }); throw forbidden(reason); }
    if (!store.activeLicense(u.id)) throw forbidden('You need an active license to download the loader.');
    const rel = store.latestRelease('stable') || store.latestRelease('beta');
    if (!rel) throw notFound('No release has been published yet.');
    store.logEvent('download', ctx, { user: u, meta: rel.version });
    if (!rel.stored_file) return res.json({ url: rel.url, version: rel.version });
    const expiresAt = Date.now() + cfg.downloadLinkSeconds * 1000;
    const token = signDownloadToken(store.downloadSecret, { releaseId: rel.id, userId: u.id, expiresAt });
    res.json({ url: `/dl/${token}`, version: rel.version });
  }));

  return r;
}
