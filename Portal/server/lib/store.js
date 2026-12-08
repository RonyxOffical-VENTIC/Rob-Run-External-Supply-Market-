import crypto from 'node:crypto';
import { bad, conflict, forbidden } from './http.js';
import { hashToken, isPlausibleKey, newToken, normalizeKey, uuid } from './security.js';
import { tx } from '../db.js';

const DAY = 86400000;

export function formatBytes(n) {
  if (!Number.isFinite(n) || n <= 0) return '';
  const u = ['B', 'KB', 'MB', 'GB'];
  let i = 0, v = n;
  while (v >= 1024 && i < u.length - 1) { v /= 1024; i++; }
  return `${v.toFixed(i ? 1 : 0)} ${u[i]}`;
}

/** Data access + domain rules shared by the website API and the loader API. */
export function createStore(db, cfg) {
  const cache = new Map();
  const sql = (text) => { let s = cache.get(text); if (!s) { s = db.prepare(text); cache.set(text, s); } return s; };

  /* ---------------- kv / secrets ---------------- */
  const kvGet = (key) => sql('SELECT value FROM kv WHERE key = ?').get(key)?.value ?? null;
  const kvSet = (key, value) => sql('INSERT INTO kv(key, value) VALUES (?, ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value').run(key, value);
  let downloadSecret = kvGet('download_secret');
  if (!downloadSecret) { downloadSecret = crypto.randomBytes(32).toString('base64'); kvSet('download_secret', downloadSecret); }

  /* ---------------- events ---------------- */
  const logEvent = (type, ctx, { user = null, username = null, meta = null } = {}) => {
    sql('INSERT INTO events(id, type, user_id, username, ip, ua, created_at, meta) VALUES (?,?,?,?,?,?,?,?)')
      .run(uuid(), type, user ? user.id : null, user ? user.username : username, ctx.ip || null, ctx.ua || null, Date.now(), meta == null ? null : String(meta).slice(0, 200));
  };
  const toEvent = (r) => ({ id: r.id, type: r.type, userId: r.user_id, username: r.username, ip: r.ip, ua: r.ua, createdAt: r.created_at, meta: r.meta ?? undefined });

  /* ---------------- blacklist ---------------- */
  const isBlacklisted = (type, value) => !!value && !!sql('SELECT 1 FROM blacklist WHERE type = ? AND value = ?').get(type, String(value));
  const userBlockReason = (user, ip) => {
    if (isBlacklisted('user', user.username) || isBlacklisted('user', user.id)) return 'This account has been suspended.';
    if (user.hwid && isBlacklisted('hwid', user.hwid)) return 'This hardware has been blocked.';
    if (ip && isBlacklisted('ip', ip)) return 'Access from your network has been blocked.';
    return null;
  };

  /* ---------------- licenses ---------------- */
  const toLicense = (r) => {
    const out = { key: r.key, durationDays: r.duration_days, status: r.status, createdAt: r.created_at };
    if (r.activated_at != null) out.activatedAt = r.activated_at;
    if (r.expires_at != null) out.expiresAt = r.expires_at;
    return out;
  };
  const licensesOf = (userId) => sql('SELECT * FROM licenses WHERE user_id = ? ORDER BY COALESCE(activated_at, created_at) ASC').all(userId).map(toLicense);

  /** Best currently valid license (lifetime first, then latest expiry), or null. */
  const activeLicense = (userId, now = Date.now()) => sql(`
    SELECT l.* FROM licenses l
    WHERE l.user_id = ? AND l.status = 'active' AND (l.expires_at IS NULL OR l.expires_at > ?)
      AND NOT EXISTS (SELECT 1 FROM blacklist b WHERE b.type = 'license' AND b.value = l.key)
    ORDER BY (l.expires_at IS NULL) DESC, l.expires_at DESC LIMIT 1`).get(userId, now) || null;

  /** Validates a key for redemption and returns its row; throws a user-facing HttpError otherwise. */
  const findRedeemable = (rawKey) => {
    const key = normalizeKey(rawKey);
    if (!isPlausibleKey(key)) throw bad('Please enter a valid license key.');
    const row = sql('SELECT * FROM licenses WHERE key = ?').get(key);
    if (!row) throw bad('License key not found.');
    if (row.status === 'revoked' || isBlacklisted('license', key)) throw forbidden('This license has been revoked.');
    if (row.status !== 'unused') throw conflict('This license has already been redeemed.');
    return row;
  };
  const activate = (key, userId, now = Date.now()) => {
    const row = sql('SELECT duration_days FROM licenses WHERE key = ?').get(key);
    const exp = row.duration_days ? now + row.duration_days * DAY : null;
    const res = sql("UPDATE licenses SET status = 'active', user_id = ?, activated_at = ?, expires_at = ? WHERE key = ? AND status = 'unused'").run(userId, now, exp, key);
    if (res.changes !== 1) throw conflict('This license has already been redeemed.');
  };

  /* ---------------- users ---------------- */
  const userById = (id) => sql('SELECT * FROM users WHERE id = ?').get(id) || null;
  const userByName = (name) => sql('SELECT * FROM users WHERE username = ?').get(name) || null;
  const toUser = (r) => {
    let discord = null;
    if (r.discord_json) { try { discord = JSON.parse(r.discord_json); } catch { discord = null; } }
    return { id: r.id, username: r.username, createdAt: r.created_at, lastLogin: r.last_login, hwid: r.hwid, discord, licenses: licensesOf(r.id) };
  };

  /* ---------------- sessions ---------------- */
  const createSession = (kind, subject, ttlMs, ip) => {
    const token = newToken(), now = Date.now();
    sql('INSERT INTO sessions(token_hash, kind, subject, created_at, expires_at, ip) VALUES (?,?,?,?,?,?)').run(hashToken(token), kind, subject, now, now + ttlMs, ip || null);
    return { token, expiresAt: now + ttlMs };
  };
  const findSession = (kind, token) => {
    if (!token || typeof token !== 'string' || token.length > 200) return null;
    const row = sql('SELECT * FROM sessions WHERE token_hash = ? AND kind = ?').get(hashToken(token), kind);
    if (!row) return null;
    if (row.expires_at <= Date.now()) { sql('DELETE FROM sessions WHERE token_hash = ?').run(row.token_hash); return null; }
    return row;
  };
  const deleteSession = (token) => { if (token) sql('DELETE FROM sessions WHERE token_hash = ?').run(hashToken(token)); };
  const deleteSessionsFor = (subject, kinds, exceptToken = null) => {
    const except = exceptToken ? hashToken(exceptToken) : '';
    for (const kind of kinds) sql('DELETE FROM sessions WHERE kind = ? AND subject = ? AND token_hash <> ?').run(kind, subject, except);
  };

  /* ---------------- releases ---------------- */
  const toRelease = (r, { admin = false } = {}) => {
    const out = {
      id: r.id, version: r.version, channel: r.channel, fileName: r.file_name, size: formatBytes(r.size_bytes), sizeBytes: r.size_bytes ?? null,
      sha256: r.sha256 || '', notes: r.notes || '', createdAt: r.created_at, hasFile: !!(r.stored_file || r.url), signed: !!r.signature,
    };
    if (admin) { out.url = r.url || ''; out.hosted = !!r.stored_file; out.signature = r.signature || ''; }
    return out;
  };
  const releaseById = (id) => sql('SELECT * FROM releases WHERE id = ?').get(id) || null;
  const allReleases = () => sql('SELECT * FROM releases ORDER BY created_at DESC').all();
  /** Release a customer or loader should receive: newest stable (beta channel also considers betas). Needs a file. */
  const latestRelease = (channel = 'stable', { signedOnly = false } = {}) => {
    const rows = allReleases().filter((r) => (r.stored_file || r.url) && (!signedOnly || (r.signature && r.sha256 && r.size_bytes)));
    const pool = channel === 'beta' ? rows : rows.filter((r) => r.channel === 'stable');
    return pool[0] || null;
  };

  return {
    db, cfg, tx: (fn) => tx(db, fn), sql,
    kvGet, kvSet, downloadSecret,
    logEvent, toEvent,
    isBlacklisted, userBlockReason,
    toLicense, licensesOf, activeLicense, findRedeemable, activate,
    userById, userByName, toUser,
    createSession, findSession, deleteSession, deleteSessionsFor,
    toRelease, releaseById, allReleases, latestRelease,
  };
}
