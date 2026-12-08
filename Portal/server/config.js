import path from 'node:path';
import { fileURLToPath } from 'node:url';

export const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');

/** Loads .env (if present) into process.env without overriding real environment variables. */
export function loadEnvFile(file = path.join(ROOT, '.env')) {
  try { process.loadEnvFile(file); } catch (err) { if (err.code !== 'ENOENT') throw err; }
}

const int = (v, d, min = -Infinity, max = Infinity) => {
  if (v === undefined || v === '') return d;
  const n = Number.parseInt(v, 10);
  if (!Number.isFinite(n) || n < min || n > max) throw new Error(`Invalid numeric setting: ${v}`);
  return n;
};
const bool = (v, d = false) => (v === undefined || v === '' ? d : /^(1|true|yes|on)$/i.test(v));

/** Reads the configuration from an env object (process.env by default). */
export function readConfig(env = process.env) {
  const dataDir = path.resolve(env.DATA_DIR || path.join(ROOT, 'data'));
  const trust = env.TRUST_PROXY;
  return {
    host: env.HOST || '127.0.0.1',
    port: int(env.PORT, 8080, 0, 65535),
    dataDir,
    webDir: path.resolve(env.WEB_DIR || path.join(ROOT, 'web', 'dist')),
    publicUrl: (env.PUBLIC_URL || '').replace(/\/+$/, ''),
    // "1" = trust one proxy hop (your reverse proxy / Cloudflare). Leave empty when exposed directly.
    trustProxy: trust === undefined || trust === '' ? false : /^\d+$/.test(trust) ? Number(trust) : trust,
    cookieSecure: bool(env.COOKIE_SECURE, false),
    allowedOrigins: (env.ALLOWED_ORIGINS || '').split(',').map((s) => s.trim()).filter(Boolean),
    adminUsername: env.ADMIN_USERNAME || 'admin',
    adminPassword: env.ADMIN_PASSWORD || '',
    sessionDays: int(env.SESSION_DAYS, 14, 1, 365),
    adminSessionHours: int(env.ADMIN_SESSION_HOURS, 12, 1, 168),
    loaderTokenMinutes: int(env.LOADER_TOKEN_MINUTES, 120, 5, 1440),
    hwidResetCooldownHours: int(env.HWID_RESET_COOLDOWN_HOURS, 24, 0, 24 * 365),
    eventRetentionDays: int(env.EVENT_RETENTION_DAYS, 90, 1, 3650),
    maxUploadMb: int(env.MAX_UPLOAD_MB, 200, 1, 2048),
    downloadLinkSeconds: int(env.DOWNLOAD_LINK_SECONDS, 300, 30, 3600),
    discord: {
      clientId: env.DISCORD_CLIENT_ID || '',
      clientSecret: env.DISCORD_CLIENT_SECRET || '',
      redirectUri: env.DISCORD_REDIRECT_URI || '',
      botToken: env.DISCORD_BOT_TOKEN || '',
      guildId: env.DISCORD_GUILD_ID || '',
      customerRoleId: env.DISCORD_CUSTOMER_ROLE_ID || '',
    },
    store: { name: env.STORE_NAME || 'SupplyMarket', url: env.STORE_URL || '' },
  };
}
