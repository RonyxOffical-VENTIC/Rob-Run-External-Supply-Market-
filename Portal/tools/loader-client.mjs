/*
 * Reference implementation of the loader <-> portal protocol (also usable as a command-line updater).
 * Port this logic to the native loader; every check below is required for the update to be safe.
 *
 *   PORTAL_URL=https://ware.example.com SW_USER=name SW_PASS=secret SW_HWID=HW-... \
 *   SW_PUBKEY=<64 hex chars, PINNED inside the loader build> CURRENT_VERSION=1.0.0 node tools/loader-client.mjs [out-file]
 *
 * The public key must be compiled into the loader. Never fetch it from the same server you are verifying.
 */
import crypto from 'node:crypto';
import fs from 'node:fs';

const env = (k, d) => process.env[k] ?? d;
const base = env('PORTAL_URL', 'http://127.0.0.1:8080').replace(/\/+$/, '');
const pubHex = env('SW_PUBKEY', '');
if (!/^[0-9a-f]{64}$/i.test(pubHex)) { console.error('SW_PUBKEY (64 hex chars) is required.'); process.exitCode = 2; }
const current = env('CURRENT_VERSION', '');
const out = process.argv[2] || 'update.bin';

const json = async (url, init) => {
  const res = await fetch(url, init);
  const data = await res.json().catch(() => ({}));
  if (!res.ok) throw new Error(`${res.status} ${data.error || res.statusText}`);
  return data;
};

async function main() {
  // 1) Sign in. The first successful start binds the license to this hardware ID.
  const auth = await json(`${base}/api/loader/auth`, {
    method: 'POST', headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ username: env('SW_USER', ''), password: env('SW_PASS', ''), hwid: env('SW_HWID', ''), version: current }),
  });
  console.log(`signed in as ${auth.username}; license ${auth.license.expiresAt ? `valid until ${new Date(auth.license.expiresAt).toISOString()}` : 'lifetime'}`);

  // 2) Ask for an update.
  const q = new URLSearchParams({ channel: env('CHANNEL', 'stable'), ...(current ? { current } : {}) });
  const upd = await json(`${base}/api/loader/update?${q}`, { headers: { Authorization: `Bearer ${auth.token}` } });
  if (!upd.updateAvailable) { console.log('already up to date', upd.latest ? `(latest ${upd.latest.version})` : ''); return; }
  const L = upd.latest;
  console.log(`update available: ${L.version} (${L.size} bytes)`);

  // 3) Verify the signature BEFORE downloading anything, using the pinned public key.
  const spki = Buffer.concat([Buffer.from('302a300506032b6570032100', 'hex'), Buffer.from(pubHex, 'hex')]);
  const pub = crypto.createPublicKey({ key: spki, format: 'der', type: 'spki' });
  const message = `supplyware-release-v1\n${L.version}\n${L.sha256}\n${L.size}`;
  if (!crypto.verify(null, Buffer.from(message), pub, Buffer.from(L.signature, 'base64'))) throw new Error('Signature check FAILED. Refusing the update.');

  // 4) Download, enforce the signed size, compare the signed hash.
  const res = await fetch(L.url);
  if (!res.ok) throw new Error(`download failed: ${res.status}`);
  const buf = Buffer.from(await res.arrayBuffer());
  if (buf.length !== L.size) throw new Error(`size mismatch: got ${buf.length}, signed ${L.size}`);
  if (crypto.createHash('sha256').update(buf).digest('hex') !== L.sha256) throw new Error('SHA-256 mismatch. Refusing the update.');

  // 5) Write next to the target, then swap atomically (the native loader also needs to restart itself).
  fs.writeFileSync(out, buf);
  console.log(`verified and saved to ${out}`);
}

// No process.exit(): on Windows it can abort while fetch sockets are still closing.
if (!process.exitCode) main().catch((err) => { console.error(`error: ${err.message}`); process.exitCode = 1; });
