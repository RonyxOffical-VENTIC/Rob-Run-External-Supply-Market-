/* ==========================================================================
   API LAYER — the UI talks ONLY to the exported `api` object, which calls the
   SupplyWare portal backend (server/ in this repository) with JSON requests and
   an HttpOnly session cookie. IP addresses are determined by the server only.
   ========================================================================== */
import { API_CONFIG as cfg } from '../config.js';

/* ---------------- License keys: [PREFIX-]XXXX-XXXX-XXXX ---------------- */
const KEY_CHARS = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789'; // no 0/O/1/I
function randomBlock(n) {
  const out = [];
  const buf = new Uint8Array(n * 3);
  crypto.getRandomValues(buf);
  for (let i = 0; out.length < n && i < buf.length; i++) {
    if (buf[i] < 256 - (256 % KEY_CHARS.length)) out.push(KEY_CHARS[buf[i] % KEY_CHARS.length]);
  }
  while (out.length < n) out.push(KEY_CHARS[Math.floor(Math.random() * KEY_CHARS.length)]);
  return out.join('');
}
export const sanitizePrefix = (p) => String(p || '').toUpperCase().replace(/[^A-Z0-9]/g, '').slice(0, 12);
export function generateKey(prefix) {
  const body = `${randomBlock(4)}-${randomBlock(4)}-${randomBlock(4)}`;
  const p = sanitizePrefix(prefix);
  return p ? `${p}-${body}` : body;
}

/* ---------------- Event types (activity log) ---------------- */
export const EVENT_TYPES = {
  login: ['green', 'Sign in'],
  login_failed: ['amber', 'Failed sign in'],
  register: ['blue', 'Registration'],
  blocked: ['red', 'Blocked'],
  download: ['blue', 'Download'],
  hwid_reset: ['gray', 'HWID reset'],
  password_change: ['gray', 'Password changed'],
  license_redeem: ['blue', 'License redeemed'],
  discord_link: ['blue', 'Discord linked'],
  discord_unlink: ['gray', 'Discord unlinked'],
  admin_login: ['amber', 'Admin sign in'],
};

/** "Chrome · Windows" from a user-agent string */
export function shortUA(ua = '') {
  const b = /Edg\//.test(ua) ? 'Edge' : /OPR\//.test(ua) ? 'Opera' : /Firefox\//.test(ua) ? 'Firefox' : /Chrome\//.test(ua) ? 'Chrome' : /Safari\//.test(ua) ? 'Safari' : 'Unknown';
  const o = /Windows/.test(ua) ? 'Windows' : /Android/.test(ua) ? 'Android' : /iPhone|iPad/.test(ua) ? 'iOS' : /Mac OS/.test(ua) ? 'macOS' : /Linux/.test(ua) ? 'Linux' : 'Unknown';
  return `${b} · ${o}`;
}

/* ======================================================================
   REMOTE
   ====================================================================== */
async function req(method, path, body) {
  const res = await fetch(cfg.baseUrl + path, {
    method,
    credentials: 'include', // HttpOnly session cookie set by your backend
    headers: body ? { 'Content-Type': 'application/json' } : {},
    body: body ? JSON.stringify(body) : undefined,
  });
  let data = null;
  try { data = await res.json(); } catch { /* empty body */ }
  if (!res.ok) throw new Error((data && (data.error || data.message)) || `Request failed (${res.status})`);
  return data;
}

const remote = {
  auth: {
    register: (d) => req('POST', '/auth/register', d),
    login: (d) => req('POST', '/auth/login', d),
    logout: () => req('POST', '/auth/logout'),
    me: () => req('GET', '/auth/me').catch(() => null),
    changePassword: (d) => req('POST', '/account/password', d),
    redeemLicense: (d) => req('POST', '/account/licenses', d),
    resetHwid: () => req('POST', '/account/hwid-reset'),
  },
  account: {
    activity: () => req('GET', '/account/activity'),
    releases: () => req('GET', '/releases'),
    download: () => req('POST', '/account/download'),
  },
  discord: {
    exchange: (d) => req('POST', '/discord/callback', d),
    unlink: () => req('DELETE', '/discord'),
  },
  admin: {
    login: (d) => req('POST', '/admin/login', d),
    logout: () => req('POST', '/admin/logout'),
    me: () => req('GET', '/admin/me').catch(() => null),
    generateLicenses: (d) => req('POST', '/admin/licenses', d),
    listLicenses: () => req('GET', '/admin/licenses'),
    deleteLicense: (key) => req('DELETE', '/admin/licenses/' + encodeURIComponent(key)),
    listUsers: () => req('GET', '/admin/users'),
    deleteUser: (id) => req('DELETE', '/admin/users/' + encodeURIComponent(id)),
    listBlacklist: () => req('GET', '/admin/blacklist'),
    addBlacklist: (d) => req('POST', '/admin/blacklist', d),
    removeBlacklist: (id) => req('DELETE', '/admin/blacklist/' + encodeURIComponent(id)),
    listEvents: () => req('GET', '/admin/events'),
    listIps: () => req('GET', '/admin/ips'),
    listReleases: () => req('GET', '/admin/releases'),
    publishRelease: (d) => req('POST', '/admin/releases', d),
    /** Uploads the loader binary itself; the server hashes, signs and stores it. Resolves with the new release. */
    uploadRelease: (file, meta, onProgress) => new Promise((resolve, reject) => {
      const q = new URLSearchParams({ version: meta.version, channel: meta.channel, fileName: meta.fileName, notes: meta.notes || '' });
      const xhr = new XMLHttpRequest();
      xhr.open('POST', `${cfg.baseUrl}/admin/releases/upload?${q}`);
      xhr.withCredentials = true;
      xhr.setRequestHeader('Content-Type', 'application/octet-stream');
      xhr.upload.onprogress = (e) => { if (e.lengthComputable && onProgress) onProgress(e.loaded / e.total); };
      xhr.onerror = () => reject(new Error('Upload failed (network error).'));
      xhr.onload = () => {
        let data = null;
        try { data = JSON.parse(xhr.responseText); } catch { /* empty */ }
        if (xhr.status >= 200 && xhr.status < 300) resolve(data);
        else reject(new Error((data && data.error) || `Upload failed (${xhr.status})`));
      };
      xhr.send(file);
    }),
    deleteRelease: (id) => req('DELETE', '/admin/releases/' + encodeURIComponent(id)),
  },
};

/* ======================================================================
   Discord OAuth2 (Authorization Code Grant)
   The browser builds the authorize URL and receives `code` + `state`.
   The code → token exchange MUST happen on your server (client secret!).
   ====================================================================== */
export const discordOAuth = {
  get configured() { return !!cfg.discord.clientId; },
  authorizeUrl() {
    const state = randomBlock(24);
    sessionStorage.setItem('discord_oauth_state', state);
    const p = new URLSearchParams({
      client_id: cfg.discord.clientId, redirect_uri: cfg.discord.redirectUri,
      response_type: 'code', scope: cfg.discord.scopes.join(' '), state, prompt: 'consent',
    });
    return 'https://discord.com/oauth2/authorize?' + p.toString();
  },
  /** Reads ?code&state after Discord redirected back. Returns null if none. */
  readCallback() {
    const q = new URLSearchParams(window.location.search);
    if (!q.has('code') && !q.has('error')) return null;
    const expected = sessionStorage.getItem('discord_oauth_state');
    sessionStorage.removeItem('discord_oauth_state');
    window.history.replaceState(null, '', window.location.pathname + window.location.hash);
    if (q.get('error')) return { error: q.get('error_description') || q.get('error') };
    if (!expected || expected !== q.get('state')) return { error: 'Invalid OAuth state — please try again.' };
    return { code: q.get('code'), state: q.get('state') };
  },
};

export const api = remote;
