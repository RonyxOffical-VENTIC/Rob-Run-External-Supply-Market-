import crypto from 'node:crypto';

/* ---------------- Passwords (scrypt) ---------------- */
const SCRYPT = { N: 32768, r: 8, p: 1, keylen: 64, maxmem: 128 * 1024 * 1024 };

const scrypt = (password, salt, o) => new Promise((resolve, reject) => {
  crypto.scrypt(password, salt, o.keylen, { N: o.N, r: o.r, p: o.p, maxmem: SCRYPT.maxmem }, (err, key) => (err ? reject(err) : resolve(key)));
});

export async function hashPassword(password) {
  const salt = crypto.randomBytes(16);
  const key = await scrypt(password, salt, SCRYPT);
  return `scrypt$${SCRYPT.N}$${SCRYPT.r}$${SCRYPT.p}$${salt.toString('base64')}$${key.toString('base64')}`;
}

export async function verifyPassword(password, stored) {
  const parts = String(stored || '').split('$');
  if (parts.length !== 6 || parts[0] !== 'scrypt') return false;
  const [, N, r, p, salt, hash] = parts;
  const expected = Buffer.from(hash, 'base64');
  const key = await scrypt(password, Buffer.from(salt, 'base64'), { N: +N, r: +r, p: +p, keylen: expected.length });
  return key.length === expected.length && crypto.timingSafeEqual(key, expected);
}

/** Hash of a random password, used to burn the same time when the account does not exist. */
let dummyHash = null;
export async function burnPasswordTime(password) {
  dummyHash ||= await hashPassword(crypto.randomBytes(8).toString('hex'));
  await verifyPassword(password, dummyHash);
}

/* ---------------- Session tokens ---------------- */
export const newToken = () => crypto.randomBytes(32).toString('base64url');
export const hashToken = (token) => crypto.createHash('sha256').update(String(token)).digest('hex');
export const uuid = () => crypto.randomUUID();

/* ---------------- Signed short-lived download links ---------------- */
export function signDownloadToken(secret, { releaseId, userId, expiresAt }) {
  const payload = Buffer.from(JSON.stringify({ r: releaseId, u: userId, e: expiresAt })).toString('base64url');
  const sig = crypto.createHmac('sha256', secret).update(payload).digest('base64url');
  return `${payload}.${sig}`;
}

export function verifyDownloadToken(secret, token, now = Date.now()) {
  const [payload, sig, extra] = String(token || '').split('.');
  if (!payload || !sig || extra !== undefined) return null;
  const expected = crypto.createHmac('sha256', secret).update(payload).digest();
  const given = Buffer.from(sig, 'base64url');
  if (given.length !== expected.length || !crypto.timingSafeEqual(given, expected)) return null;
  let data;
  try { data = JSON.parse(Buffer.from(payload, 'base64url').toString('utf8')); } catch { return null; }
  if (!data || typeof data.e !== 'number' || data.e < now) return null;
  return { releaseId: data.r, userId: data.u, expiresAt: data.e };
}

/* ---------------- Rate limiting (in memory, per key) ---------------- */
export class RateLimiter {
  constructor({ limit, windowMs }) { this.limit = limit; this.windowMs = windowMs; this.hits = new Map(); }
  /** Registers one hit; returns true while under the limit. */
  hit(key, now = Date.now()) {
    const list = (this.hits.get(key) || []).filter((t) => now - t < this.windowMs);
    list.push(now);
    this.hits.set(key, list);
    return list.length <= this.limit;
  }
  isLimited(key, now = Date.now()) {
    const list = (this.hits.get(key) || []).filter((t) => now - t < this.windowMs);
    return list.length >= this.limit;
  }
  reset(key) { this.hits.delete(key); }
  sweep(now = Date.now()) {
    for (const [k, list] of this.hits) { const keep = list.filter((t) => now - t < this.windowMs); if (keep.length) this.hits.set(k, keep); else this.hits.delete(k); }
  }
}

/* ---------------- License keys: [PREFIX-]XXXX-XXXX-XXXX ---------------- */
const KEY_CHARS = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789'; // no 0/O/1/I
const block = (n) => Array.from({ length: n }, () => KEY_CHARS[crypto.randomInt(KEY_CHARS.length)]).join('');
export const sanitizePrefix = (p) => String(p || '').toUpperCase().replace(/[^A-Z0-9]/g, '').slice(0, 12);
export const generateKey = (prefix) => {
  const body = `${block(4)}-${block(4)}-${block(4)}`;
  const pre = sanitizePrefix(prefix);
  return pre ? `${pre}-${body}` : body;
};
export const normalizeKey = (k) => String(k || '').trim().toUpperCase();
export const isPlausibleKey = (k) => /^[A-Z0-9-]{4,40}$/.test(k);
