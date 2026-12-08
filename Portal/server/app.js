import fs from 'node:fs';
import path from 'node:path';
import express from 'express';
import { COOKIE_ADMIN, COOKIE_USER, HttpError, clientIp, clientUA, parseCookies, unauthorized } from './lib/http.js';
import { RateLimiter } from './lib/security.js';
import { createStore } from './lib/store.js';
import { accountRoutes } from './routes/account.js';
import { adminRoutes, adminUploadRoutes } from './routes/admin.js';
import { authRoutes } from './routes/auth.js';
import { discordRoutes } from './routes/discord.js';
import { downloadRoutes } from './routes/downloads.js';
import { loaderRoutes } from './routes/loader.js';

const CSP = [
  "default-src 'self'",
  "script-src 'self'",
  "style-src 'self' 'unsafe-inline' https://fonts.googleapis.com",
  "font-src 'self' https://fonts.gstatic.com",
  "img-src 'self' data: https://cdn.discordapp.com",
  "connect-src 'self'",
  "object-src 'none'",
  "base-uri 'self'",
  "form-action 'self'",
  "frame-ancestors 'none'",
].join('; ');

export function createApp({ cfg, db, signer, log = console.log }) {
  const store = createStore(db, cfg);
  const limits = {
    login: new RateLimiter({ limit: 10, windowMs: 15 * 60 * 1000 }),     // failed sign-ins per IP
    register: new RateLimiter({ limit: 10, windowMs: 60 * 60 * 1000 }),  // registration attempts per IP
    admin: new RateLimiter({ limit: 5, windowMs: 15 * 60 * 1000 }),      // failed admin sign-ins per IP
    discord: new RateLimiter({ limit: 20, windowMs: 15 * 60 * 1000 }),
  };
  const sweeper = setInterval(() => Object.values(limits).forEach((l) => l.sweep()), 10 * 60 * 1000);
  sweeper.unref();

  const app = express();
  app.disable('x-powered-by');
  app.set('trust proxy', cfg.trustProxy);

  app.use((req, res, next) => {
    res.set({
      'Content-Security-Policy': CSP,
      'X-Content-Type-Options': 'nosniff',
      'Referrer-Policy': 'same-origin',
      'X-Frame-Options': 'DENY',
      'Permissions-Policy': 'camera=(), microphone=(), geolocation=()',
      'Cross-Origin-Opener-Policy': 'same-origin',
    });
    if (cfg.cookieSecure || req.secure) res.set('Strict-Transport-Security', 'max-age=15552000');
    const t0 = Date.now();
    res.on('finish', () => log(`${new Date().toISOString()} ${clientIp(req)} ${req.method} ${req.path} ${res.statusCode} ${Date.now() - t0}ms`));
    next();
  });

  /* Runtime config for the frontend (no secrets). Loaded by index.html as a plain script. */
  app.get('/config.js', (req, res) => {
    const conf = { discordClientId: cfg.discord.clientId || '', store: cfg.store };
    res.type('application/javascript').set('Cache-Control', 'no-store').send(`window.__SW_CONFIG__=${JSON.stringify(conf).replace(/</g, '\\u003c')};`);
  });

  /* ---------------- shared request context ---------------- */
  const ctxOf = (req) => ({ ip: clientIp(req), ua: clientUA(req) });
  const cookieOpts = (req, maxAge) => ({ httpOnly: true, sameSite: 'lax', secure: cfg.cookieSecure || req.secure, path: '/', maxAge });
  const sessionFrom = (req, cookie, kind) => {
    const token = parseCookies(req.headers.cookie)[cookie];
    const row = store.findSession(kind, token);
    return row ? { token, row } : null;
  };
  const requireUser = (req, res, next) => {
    const s = sessionFrom(req, COOKIE_USER, 'web');
    const user = s && store.userById(s.row.subject);
    if (!user) return next(unauthorized());
    req.user = user; req.sessionToken = s.token;
    next();
  };
  const requireAdmin = (req, res, next) => {
    const s = sessionFrom(req, COOKIE_ADMIN, 'admin');
    if (!s) return next(unauthorized('Admin sign-in required.'));
    req.admin = { username: s.row.subject }; req.sessionToken = s.token;
    next();
  };

  /* ---------------- API ---------------- */
  const api = express.Router();

  // CSRF defence: browsers always send Origin on cross-site writes; reject foreign origins.
  const allowedHosts = new Set(cfg.allowedOrigins.map((o) => { try { return new URL(o).host; } catch { return o; } }));
  if (cfg.publicUrl) { try { allowedHosts.add(new URL(cfg.publicUrl).host); } catch { /* ignore */ } }
  api.use((req, res, next) => {
    if (req.method === 'GET' || req.method === 'HEAD' || req.method === 'OPTIONS') return next();
    const origin = req.get('origin');
    if (!origin) return next();
    let host = '';
    try { host = new URL(origin).host; } catch { /* invalid */ }
    if (host && (host === req.get('host') || allowedHosts.has(host))) return next();
    next(new HttpError(403, 'Cross-origin request blocked.'));
  });

  const c = { cfg, store, signer, limits, ctxOf, cookieOpts, requireUser, requireAdmin, sessionFrom };

  // Admin upload streams the raw body, so it is registered before the JSON parser.
  api.use('/admin/releases/upload', adminUploadRoutes(c));
  api.use(express.json({ limit: '64kb', strict: true }));
  api.use((req, res, next) => {
    const hasBody = req.headers['content-length'] && req.headers['content-length'] !== '0';
    if (hasBody && !req.is('application/json')) return next(new HttpError(415, 'Content-Type must be application/json.'));
    next();
  });
  api.use('/auth', authRoutes(c));
  api.use('/account', accountRoutes(c));
  api.use('/discord', discordRoutes(c));
  api.use('/admin', adminRoutes(c));
  api.use('/loader', loaderRoutes(c));
  api.get('/releases', requireUser, (req, res) => {
    const rows = store.allReleases();
    const topIdx = rows.findIndex((r) => r.channel === 'stable' && (r.stored_file || r.url));
    if (topIdx > 0) rows.unshift(...rows.splice(topIdx, 1)); // the file offered by /account/download comes first
    res.json(rows.map((r) => store.toRelease(r)));
  });
  api.get('/update-key', (req, res) => res.json({ algorithm: 'ed25519', publicKeyHex: signer.publicKeyHex, domain: 'supplyware-release-v1' }));
  api.get('/status', (req, res) => {
    const latest = store.latestRelease('stable');
    res.json({ ok: true, service: 'supplyware-portal', time: Date.now(), latestStable: latest ? latest.version : null });
  });
  api.use((req, res, next) => next(new HttpError(404, 'Unknown API endpoint.')));
  app.use('/api', api);

  /* Signed download links live outside /api so they can be opened directly in a browser or by the loader. */
  app.use('/dl', downloadRoutes(c));

  /* ---------------- frontend (built Vite app) ---------------- */
  const indexFile = path.join(cfg.webDir, 'index.html');
  if (fs.existsSync(indexFile)) {
    app.use('/assets', express.static(path.join(cfg.webDir, 'assets'), { immutable: true, maxAge: '365d', fallthrough: false }));
    app.use(express.static(cfg.webDir, { index: false, maxAge: '1h' }));
    app.get(/^\/(?!api\/|dl\/).*/, (req, res) => res.set('Cache-Control', 'no-cache').sendFile(indexFile));
  } else {
    app.get('/', (req, res) => res.status(503).type('text/plain').send('Web build missing. Run "npm run build" first.'));
  }

  /* ---------------- errors ---------------- */
  // eslint-disable-next-line no-unused-vars
  app.use((err, req, res, next) => {
    if (err instanceof HttpError) return res.status(err.status).json({ error: err.message });
    if (err && err.type === 'entity.parse.failed') return res.status(400).json({ error: 'Invalid JSON.' });
    if (err && err.type === 'entity.too.large') return res.status(413).json({ error: 'Request too large.' });
    log(`ERROR ${req.method} ${req.path}: ${err && err.stack ? err.stack : err}`);
    res.status(500).json({ error: 'Internal server error.' });
  });

  return { app, store, limits, stop: () => clearInterval(sweeper) };
}
