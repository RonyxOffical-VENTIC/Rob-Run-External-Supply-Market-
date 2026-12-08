import crypto from 'node:crypto';
import { hashPassword } from './security.js';

/**
 * Makes sure an admin account exists.
 *  - ADMIN_PASSWORD set  -> that account is created (only when no admin exists yet).
 *  - otherwise           -> a random password is generated and returned ONCE so it can be printed to the console.
 * Returns { username, password } when an account was just created, else null.
 */
export async function bootstrapAdmin(store, cfg) {
  const exists = store.sql('SELECT COUNT(*) AS n FROM admins').get().n > 0;
  if (exists) return null;
  const password = cfg.adminPassword || crypto.randomBytes(15).toString('base64url');
  if (password.length < 10) throw new Error('ADMIN_PASSWORD must be at least 10 characters.');
  const hash = await hashPassword(password);
  store.sql('INSERT INTO admins(username, pass_hash, created_at) VALUES (?,?,?)').run(cfg.adminUsername, hash, Date.now());
  return { username: cfg.adminUsername, password, generated: !cfg.adminPassword };
}

/** Removes expired sessions and events older than the retention window. */
export function runCleanup(store, cfg, now = Date.now()) {
  const s = store.sql('DELETE FROM sessions WHERE expires_at <= ?').run(now).changes;
  const e = store.sql('DELETE FROM events WHERE created_at < ?').run(now - cfg.eventRetentionDays * 86400000).changes;
  return { sessions: Number(s), events: Number(e) };
}
