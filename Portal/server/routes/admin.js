import crypto from 'node:crypto';
import fs from 'node:fs';
import net from 'node:net';
import path from 'node:path';
import { Transform } from 'node:stream';
import { pipeline } from 'node:stream/promises';
import express from 'express';
import { COOKIE_ADMIN, HttpError, bad, conflict, notFound, str, wrap } from '../lib/http.js';
import { burnPasswordTime, generateKey, sanitizePrefix, uuid, verifyPassword } from '../lib/security.js';
import { insertRelease } from '../lib/releases.js';
import { isValidVersion } from '../lib/version.js';

const MAX_NOTES = 5000;
const SAFE_NAME = /^[A-Za-z0-9._ -]{1,80}$/;

export function adminRoutes(c) {
  const { cfg, store, signer, limits, ctxOf, cookieOpts, requireAdmin } = c;
  const r = express.Router();
  const ttl = cfg.adminSessionHours * 3600000;

  /* ---------------- session ---------------- */
  r.post('/login', wrap(async (req, res) => {
    const ctx = ctxOf(req);
    if (limits.admin.isLimited(ctx.ip)) throw new HttpError(429, 'Too many failed attempts. Please try again in a few minutes.');
    const username = str(req.body, 'username', { max: 40 });
    const password = str(req.body, 'password', { max: 200, trim: false });
    const row = store.sql('SELECT * FROM admins WHERE username = ?').get(username);
    const ok = row ? await verifyPassword(password, row.pass_hash) : (await burnPasswordTime(password), false);
    if (!ok) { limits.admin.hit(ctx.ip); store.logEvent('login_failed', ctx, { username, meta: 'admin' }); throw new HttpError(401, 'Invalid username or password.'); }
    limits.admin.reset(ctx.ip);
    store.logEvent('admin_login', ctx, { username: row.username });
    const { token } = store.createSession('admin', row.username, ttl, ctx.ip);
    res.cookie(COOKIE_ADMIN, token, cookieOpts(req, ttl));
    res.json({ username: row.username });
  }));

  r.post('/logout', (req, res) => {
    const s = c.sessionFrom(req, COOKIE_ADMIN, 'admin');
    if (s) store.deleteSession(s.token);
    res.clearCookie(COOKIE_ADMIN, { path: '/' });
    res.json({ ok: true });
  });

  r.get('/me', requireAdmin, (req, res) => res.json({ username: req.admin.username }));

  r.use(requireAdmin);

  /* ---------------- licenses ---------------- */
  r.post('/licenses', wrap(async (req, res) => {
    const prefix = sanitizePrefix(str(req.body, 'prefix', { max: 40 }));
    const count = Number(req.body?.count), days = Number(req.body?.durationDays);
    if (!Number.isInteger(count) || count < 1 || count > 500) throw bad('Count must be between 1 and 500.');
    if (!Number.isInteger(days) || days < 0 || days > 3650) throw bad('Duration must be 0 (lifetime) to 3650 days.');
    const keys = store.tx(() => {
      const out = [], now = Date.now();
      const ins = store.sql("INSERT OR IGNORE INTO licenses(key, duration_days, status, created_at) VALUES (?, ?, 'unused', ?)");
      for (let guard = 0; out.length < count && guard < count * 20; guard++) {
        const key = generateKey(prefix);
        if (ins.run(key, days, now).changes === 1) out.push(key);
      }
      if (out.length < count) throw new HttpError(500, 'Could not generate enough unique keys.');
      return out;
    });
    res.status(201).json({ keys });
  }));

  r.get('/licenses', (req, res) => {
    const rows = store.sql(`
      SELECT l.*, u.username,
        EXISTS (SELECT 1 FROM blacklist b WHERE b.type = 'license' AND b.value = l.key) AS blacklisted
      FROM licenses l LEFT JOIN users u ON u.id = l.user_id ORDER BY l.created_at DESC, l.key LIMIT 20000`).all();
    res.json(rows.map((row) => ({ ...store.toLicense(row), username: row.username || null, blacklisted: !!row.blacklisted })));
  });

  r.delete('/licenses/:key', (req, res) => {
    const res1 = store.sql('DELETE FROM licenses WHERE key = ?').run(String(req.params.key).toUpperCase());
    if (!res1.changes) throw notFound('License not found.');
    res.json({ ok: true });
  });

  /* ---------------- users ---------------- */
  r.get('/users', (req, res) => {
    const counts = new Map(store.sql('SELECT user_id, COUNT(DISTINCT ip) AS n FROM events WHERE user_id IS NOT NULL GROUP BY user_id').all().map((x) => [x.user_id, x.n]));
    const rows = store.sql('SELECT * FROM users ORDER BY created_at DESC LIMIT 20000').all();
    res.json(rows.map((u) => ({
      ...store.toUser(u), ipCount: counts.get(u.id) || 0, lastIp: u.last_ip || undefined,
      blacklisted: store.isBlacklisted('user', u.username) || store.isBlacklisted('user', u.id) || (!!u.hwid && store.isBlacklisted('hwid', u.hwid)) || (!!u.last_ip && store.isBlacklisted('ip', u.last_ip)),
    })));
  });

  r.delete('/users/:id', (req, res) => {
    const id = String(req.params.id);
    if (!store.userById(id)) throw notFound('User not found.');
    store.tx(() => {
      store.sql("UPDATE licenses SET status = 'revoked' WHERE user_id = ?").run(id);
      store.deleteSessionsFor(id, ['web', 'loader']);
      store.sql('DELETE FROM users WHERE id = ?').run(id);
    });
    res.json({ ok: true });
  });

  /* ---------------- blacklist ---------------- */
  const toBlacklist = (b) => ({ id: b.id, type: b.type, value: b.value, reason: b.reason, createdAt: b.created_at });
  r.get('/blacklist', (req, res) => res.json(store.sql('SELECT * FROM blacklist ORDER BY created_at DESC').all().map(toBlacklist)));

  r.post('/blacklist', (req, res) => {
    const type = str(req.body, 'type', { max: 10 });
    let value = str(req.body, 'value', { max: 120, min: 1 });
    const reason = str(req.body, 'reason', { max: 200 }) || '—';
    if (!['user', 'license', 'hwid', 'ip'].includes(type)) throw bad('Invalid type.');
    if (type === 'ip' && !net.isIP(value)) throw bad('Please enter a valid IPv4 or IPv6 address.');
    if (type === 'license') value = value.toUpperCase();
    if (store.isBlacklisted(type, value)) throw conflict('Already blacklisted.');
    const entry = { id: uuid(), type, value, reason, created_at: Date.now() };
    store.tx(() => {
      store.sql('INSERT INTO blacklist(id, type, value, reason, created_at) VALUES (?,?,?,?,?)').run(entry.id, type, value, reason, entry.created_at);
      if (type === 'license') store.sql("UPDATE licenses SET status = 'revoked' WHERE key = ?").run(value);
      if (type === 'user') {
        const u = store.userByName(value) || store.userById(value);
        if (u) store.deleteSessionsFor(u.id, ['web', 'loader']);
      }
      if (type === 'hwid') {
        for (const u of store.sql('SELECT id FROM users WHERE hwid = ?').all(value)) store.deleteSessionsFor(u.id, ['web', 'loader']);
      }
    });
    res.status(201).json(toBlacklist(entry));
  });

  r.delete('/blacklist/:id', (req, res) => {
    const e = store.sql('SELECT * FROM blacklist WHERE id = ?').get(String(req.params.id));
    if (!e) throw notFound('Entry not found.');
    store.tx(() => {
      if (e.type === 'license') store.sql("UPDATE licenses SET status = CASE WHEN user_id IS NULL THEN 'unused' ELSE 'active' END WHERE key = ? AND status = 'revoked'").run(e.value);
      store.sql('DELETE FROM blacklist WHERE id = ?').run(e.id);
    });
    res.json({ ok: true });
  });

  /* ---------------- activity + IP tracking ---------------- */
  r.get('/events', (req, res) => res.json(store.sql('SELECT * FROM events ORDER BY created_at DESC LIMIT 1000').all().map(store.toEvent)));

  r.get('/ips', (req, res) => {
    const rows = store.sql(`
      SELECT e.ip, COUNT(*) AS events, SUM(CASE WHEN e.type = 'login_failed' THEN 1 ELSE 0 END) AS failed,
             MIN(e.created_at) AS first_seen, MAX(e.created_at) AS last_seen,
             (SELECT ua FROM events x WHERE x.ip = e.ip ORDER BY x.created_at DESC LIMIT 1) AS ua
      FROM events e WHERE e.ip IS NOT NULL GROUP BY e.ip ORDER BY last_seen DESC LIMIT 500`).all();
    const usersByIp = new Map();
    for (const x of store.sql('SELECT DISTINCT ip, username FROM events WHERE user_id IS NOT NULL AND username IS NOT NULL AND ip IS NOT NULL').all()) {
      if (!usersByIp.has(x.ip)) usersByIp.set(x.ip, []);
      usersByIp.get(x.ip).push(x.username);
    }
    res.json(rows.map((row) => {
      const users = usersByIp.get(row.ip) || [];
      const flags = [];
      if (users.length > 1) flags.push('multi_account');
      if (row.failed >= 5) flags.push('brute_force');
      return { ip: row.ip, users, events: row.events, failed: row.failed, firstSeen: row.first_seen, lastSeen: row.last_seen, ua: row.ua || '', flags, blacklisted: store.isBlacklisted('ip', row.ip) };
    }));
  });

  /* ---------------- releases ---------------- */
  r.get('/releases', (req, res) => res.json(store.allReleases().map((x) => store.toRelease(x, { admin: true }))));

  /** Registers a release whose file lives elsewhere (https URL). Only signed when sha256 AND an exact byte size are given. */
  r.post('/releases', (req, res) => {
    const version = str(req.body, 'version', { max: 32 });
    const channel = str(req.body, 'channel', { max: 10 }) || 'stable';
    const fileName = str(req.body, 'fileName', { max: 80 });
    const url = str(req.body, 'url', { max: 500 });
    const sha256 = str(req.body, 'sha256', { max: 64 }).toLowerCase();
    const sizeRaw = str(req.body, 'size', { max: 30 });
    const notes = str(req.body, 'notes', { max: MAX_NOTES });
    if (!isValidVersion(version)) throw bad('Please enter a version like 1.2.0.');
    if (!['stable', 'beta'].includes(channel)) throw bad('Channel must be stable or beta.');
    if (!SAFE_NAME.test(fileName)) throw bad('File name may only contain letters, numbers, dots, dashes, underscores and spaces.');
    if (url && !/^https:\/\/[^\s]+$/i.test(url)) throw bad('The download URL must start with https://');
    if (sha256 && !/^[0-9a-f]{64}$/.test(sha256)) throw bad('SHA-256 must be 64 hex characters.');
    const size = /^\d{1,13}$/.test(sizeRaw) ? Number(sizeRaw) : null; // exact bytes only; "4.2 MB" is ignored
    const rel = insertRelease(store, signer, { version, channel, fileName, url, storedFile: null, size, sha256, notes });
    res.status(201).json(store.toRelease(rel, { admin: true }));
  });

  r.delete('/releases/:id', (req, res) => {
    const rel = store.releaseById(String(req.params.id));
    if (!rel) throw notFound('Release not found.');
    store.sql('DELETE FROM releases WHERE id = ?').run(rel.id);
    if (rel.stored_file) fs.rm(path.join(cfg.dataDir, 'releases', path.basename(rel.stored_file)), { force: true }, () => {});
    res.json({ ok: true });
  });

  return r;
}

/**
 * POST /api/admin/releases/upload?version=1.2.0&channel=stable&fileName=Loader.exe&notes=...
 * Body: the raw file (application/octet-stream). Streamed to disk, hashed on the fly, signed with the update key.
 */
export function adminUploadRoutes(c) {
  const { cfg, store, signer, requireAdmin } = c;
  const r = express.Router();
  const max = cfg.maxUploadMb * 1024 * 1024;

  r.post('/', requireAdmin, wrap(async (req, res) => {
    const q = req.query;
    const version = String(q.version || '').trim();
    const channel = String(q.channel || 'stable');
    const fileName = String(q.fileName || '').trim();
    const notes = String(q.notes || '').slice(0, MAX_NOTES);
    if (!isValidVersion(version)) throw bad('Please enter a version like 1.2.0.');
    if (!['stable', 'beta'].includes(channel)) throw bad('Channel must be stable or beta.');
    if (!SAFE_NAME.test(fileName)) throw bad('File name may only contain letters, numbers, dots, dashes, underscores and spaces.');
    if (store.sql('SELECT 1 FROM releases WHERE version = ?').get(version)) throw conflict('This version already exists.');
    const declared = Number(req.headers['content-length']);
    if (!Number.isFinite(declared) || declared <= 0) throw new HttpError(411, 'Content-Length is required.');
    if (declared > max) throw new HttpError(413, `File too large (limit ${cfg.maxUploadMb} MB).`);

    const dir = path.join(cfg.dataDir, 'releases');
    fs.mkdirSync(dir, { recursive: true });
    const storedFile = `${uuid()}.bin`, tmp = path.join(dir, `${storedFile}.part`), final = path.join(dir, storedFile);
    const hash = crypto.createHash('sha256');
    let size = 0;
    const meter = new Transform({
      transform(chunk, enc, cb) {
        size += chunk.length;
        if (size > max) return cb(new HttpError(413, `File too large (limit ${cfg.maxUploadMb} MB).`));
        hash.update(chunk); cb(null, chunk);
      },
    });
    try {
      await pipeline(req, meter, fs.createWriteStream(tmp, { flags: 'wx' }));
      if (size !== declared) throw bad('Upload was incomplete.');
      fs.renameSync(tmp, final);
      const rel = insertRelease(store, signer, { version, channel, fileName, url: '', storedFile, size, sha256: hash.digest('hex'), notes });
      res.status(201).json(store.toRelease(rel, { admin: true }));
    } catch (err) {
      fs.rmSync(tmp, { force: true }); fs.rmSync(final, { force: true });
      throw err;
    }
  }));

  return r;
}
