/* Admin maintenance:  npm run admin:password -- <username>      (new password is read from NEW_ADMIN_PASSWORD or prompted)
 *                     npm run admin:key                           (prints the update public key)            */
import readline from 'node:readline';
import { loadEnvFile, readConfig } from './config.js';
import { openDatabase } from './db.js';
import { hashPassword } from './lib/security.js';
import { loadOrCreateSigningKey } from './lib/signing.js';

loadEnvFile();
const cfg = readConfig();
const [cmd, arg] = process.argv.slice(2);

function ask(question) {
  return new Promise((resolve) => {
    const rl = readline.createInterface({ input: process.stdin, output: process.stdout });
    rl.question(question, (a) => { rl.close(); resolve(a); });
  });
}

if (cmd === 'key') {
  console.log(loadOrCreateSigningKey(cfg.dataDir).publicKeyHex);
} else if (cmd === 'admin-password') {
  const db = openDatabase(cfg.dataDir);
  const username = arg || cfg.adminUsername;
  const password = process.env.NEW_ADMIN_PASSWORD || (await ask(`New password for "${username}" (visible while typing): `)).trim();
  if (password.length < 10) { console.error('Password must be at least 10 characters.'); process.exit(1); }
  const hash = await hashPassword(password);
  const now = Date.now();
  db.prepare('INSERT INTO admins(username, pass_hash, created_at) VALUES (?,?,?) ON CONFLICT(username) DO UPDATE SET pass_hash = excluded.pass_hash').run(username, hash, now);
  db.prepare("DELETE FROM sessions WHERE kind = 'admin' AND subject = ?").run(username);
  console.log(`Password for admin "${username}" updated; existing admin sessions were signed out.`);
  db.close();
} else {
  console.error('Usage: node server/cli.js key | admin-password [username]');
  process.exit(1);
}
