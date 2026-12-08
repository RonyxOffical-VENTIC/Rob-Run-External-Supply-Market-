import express from 'express';
import { COOKIE_USER, HttpError, bad, conflict, forbidden, str, unauthorized, wrap } from '../lib/http.js';
import { burnPasswordTime, hashPassword, uuid, verifyPassword } from '../lib/security.js';

const USERNAME = /^[a-zA-Z0-9_.-]{3,20}$/;

export function validatePassword(pw) {
  if (pw.length < 8) throw bad('Password must be at least 8 characters.');
  if (pw.length > 128) throw bad('Password must be at most 128 characters.');
}

/** Rejects the request when the caller's IP is blacklisted (and logs a "blocked" event). */
export function guardIp(store, ctx, username) {
  if (store.isBlacklisted('ip', ctx.ip)) {
    store.logEvent('blocked', ctx, { username, meta: 'IP is blacklisted' });
    throw forbidden('Access from your network has been blocked.');
  }
}

export function authRoutes(c) {
  const { cfg, store, limits, ctxOf, cookieOpts, requireUser } = c;
  const r = express.Router();
  const ttl = cfg.sessionDays * 86400000;

  const startSession = (req, res, user) => {
    const { token } = store.createSession('web', user.id, ttl, ctxOf(req).ip);
    res.cookie(COOKIE_USER, token, cookieOpts(req, ttl));
  };

  r.post('/register', wrap(async (req, res) => {
    const ctx = ctxOf(req);
    guardIp(store, ctx, null);
    if (!limits.register.hit(ctx.ip)) throw new HttpError(429, 'Too many attempts. Please try again later.');
    const username = str(req.body, 'username', { max: 40 });
    const password = str(req.body, 'password', { max: 200, trim: false });
    const license = str(req.body, 'license', { max: 80 });
    if (!USERNAME.test(username)) throw bad('Username must be 3–20 characters (letters, numbers, _ . -).');
    validatePassword(password);
    if (store.isBlacklisted('user', username)) throw forbidden('This username is not allowed.');
    store.findRedeemable(license); // cheap pre-check before the expensive hash
    const passHash = await hashPassword(password);

    const user = store.tx(() => {
      if (store.userByName(username)) throw conflict('This username is already taken.');
      const lic = store.findRedeemable(license);
      const id = uuid(), now = Date.now();
      store.sql('INSERT INTO users(id, username, pass_hash, created_at, last_login, last_ip) VALUES (?,?,?,?,?,?)').run(id, username, passHash, now, now, ctx.ip);
      store.activate(lic.key, id, now);
      const row = store.userById(id);
      store.logEvent('register', ctx, { user: row });
      store.logEvent('license_redeem', ctx, { user: row, meta: lic.key });
      return row;
    });
    startSession(req, res, user);
    res.status(201).json(store.toUser(user));
  }));

  r.post('/login', wrap(async (req, res) => {
    const ctx = ctxOf(req);
    guardIp(store, ctx, null);
    if (limits.login.isLimited(ctx.ip)) throw new HttpError(429, 'Too many failed attempts. Please try again in a few minutes.');
    const username = str(req.body, 'username', { max: 40 });
    const password = str(req.body, 'password', { max: 200, trim: false });
    const user = store.userByName(username);
    const ok = user ? await verifyPassword(password, user.pass_hash) : (await burnPasswordTime(password), false);
    if (!ok) {
      limits.login.hit(ctx.ip);
      store.logEvent('login_failed', ctx, { user, username });
      throw unauthorized('Invalid username or password.');
    }
    const reason = store.userBlockReason(user, ctx.ip);
    if (reason) { store.logEvent('blocked', ctx, { user, meta: 'Account blacklisted' }); throw forbidden(reason); }
    limits.login.reset(ctx.ip);
    store.sql('UPDATE users SET last_login = ?, last_ip = ? WHERE id = ?').run(Date.now(), ctx.ip, user.id);
    store.logEvent('login', ctx, { user });
    startSession(req, res, user);
    res.json(store.toUser(store.userById(user.id)));
  }));

  r.post('/logout', (req, res) => {
    const token = req.headers.cookie && c.sessionFrom(req, COOKIE_USER, 'web');
    if (token) store.deleteSession(token.token);
    res.clearCookie(COOKIE_USER, { path: '/' });
    res.json({ ok: true });
  });

  r.get('/me', requireUser, (req, res) => res.json(store.toUser(req.user)));
  return r;
}
