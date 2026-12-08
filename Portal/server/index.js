import fs from 'node:fs';
import { createApp } from './app.js';
import { loadEnvFile, readConfig } from './config.js';
import { openDatabase } from './db.js';
import { bootstrapAdmin, runCleanup } from './lib/bootstrap.js';
import { loadOrCreateSigningKey } from './lib/signing.js';

loadEnvFile();
const cfg = readConfig();
fs.mkdirSync(cfg.dataDir, { recursive: true });

const db = openDatabase(cfg.dataDir);
const signer = loadOrCreateSigningKey(cfg.dataDir);
const { app, store, stop } = createApp({ cfg, db, signer });

const created = await bootstrapAdmin(store, cfg);
if (created) {
  console.log('\n  ┌─ Admin account created ─────────────────────────────');
  console.log(`  │ username: ${created.username}`);
  console.log(created.generated ? `  │ password: ${created.password}   (shown once — change it with "npm run admin:password")` : '  │ password: taken from ADMIN_PASSWORD');
  console.log('  └─────────────────────────────────────────────────────\n');
}

const cleanup = () => { try { runCleanup(store, cfg); } catch (err) { console.error('cleanup failed:', err); } };
cleanup();
const cleanupTimer = setInterval(cleanup, 6 * 3600 * 1000);
cleanupTimer.unref();

const server = app.listen(cfg.port, cfg.host, () => {
  const where = cfg.publicUrl || `http://${cfg.host === '0.0.0.0' ? '127.0.0.1' : cfg.host}:${cfg.port}`;
  console.log(`SupplyWare portal listening on ${cfg.host}:${cfg.port}  (${where})`);
  console.log(`Update public key (ed25519, hex): ${signer.publicKeyHex}`);
  if (!cfg.cookieSecure) console.log('Note: COOKIE_SECURE is off. Serve the site over HTTPS and set COOKIE_SECURE=1 in production.');
});

let closing = false;
function shutdown(signal) {
  if (closing) return;
  closing = true;
  console.log(`\n${signal} received, shutting down…`);
  stop();
  server.close(() => { try { db.close(); } finally { process.exit(0); } });
  server.closeIdleConnections?.();
  setTimeout(() => process.exit(1), 10000).unref();
}
process.on('SIGINT', () => shutdown('SIGINT'));
process.on('SIGTERM', () => shutdown('SIGTERM'));
