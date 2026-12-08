export const COOKIE_USER = 'sw_session';
export const COOKIE_ADMIN = 'sw_admin';

export class HttpError extends Error {
  constructor(status, message) { super(message); this.status = status; }
}
export const bad = (msg) => new HttpError(400, msg);
export const unauthorized = (msg = 'Not signed in.') => new HttpError(401, msg);
export const forbidden = (msg) => new HttpError(403, msg);
export const notFound = (msg = 'Not found.') => new HttpError(404, msg);
export const conflict = (msg) => new HttpError(409, msg);

/** Wraps an async route so rejections reach the Express error handler. */
export const wrap = (fn) => (req, res, next) => Promise.resolve(fn(req, res, next)).catch(next);

export function parseCookies(header) {
  const out = {};
  for (const part of String(header || '').split(';')) {
    const i = part.indexOf('=');
    if (i < 0) continue;
    const k = part.slice(0, i).trim();
    if (k && !(k in out)) { try { out[k] = decodeURIComponent(part.slice(i + 1).trim()); } catch { /* ignore malformed */ } }
  }
  return out;
}

export const clientUA = (req) => String(req.get('user-agent') || '').slice(0, 300);
export const clientIp = (req) => String(req.ip || req.socket.remoteAddress || '').replace(/^::ffff:/, '');

/** Strict string field from a JSON body (never coerces objects/arrays). */
export function str(body, key, { max = 200, min = 0, trim = true } = {}) {
  let v = body && typeof body === 'object' ? body[key] : undefined;
  if (v === undefined || v === null) v = '';
  if (typeof v !== 'string') throw bad(`Invalid value for "${key}".`);
  if (trim) v = v.trim();
  if (v.length < min) throw bad(`"${key}" is required.`);
  if (v.length > max) throw bad(`"${key}" is too long.`);
  return v;
}
