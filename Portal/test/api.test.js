import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { after, before, describe, it } from 'node:test';
import { createApp } from '../server/app.js';
import { readConfig } from '../server/config.js';
import { openDatabase } from '../server/db.js';
import { bootstrapAdmin } from '../server/lib/bootstrap.js';
import { compareVersions } from '../server/lib/version.js';
import { releaseMessage, loadOrCreateSigningKey } from '../server/lib/signing.js';

/** Minimal HTTP client with its own cookie jar. */
function client(base) {
  const jar = new Map();
  const call = async (method, url, { json, body, headers = {}, raw = false } = {}) => {
    const h = { ...headers };
    if (jar.size) h.cookie = [...jar].map(([k, v]) => `${k}=${v}`).join('; ');
    let payload = body;
    if (json !== undefined) { payload = JSON.stringify(json); h['content-type'] = 'application/json'; }
    const res = await fetch(base + url, { method, headers: h, body: payload, redirect: 'manual' });
    for (const sc of res.headers.getSetCookie()) {
      const [pair] = sc.split(';'); const i = pair.indexOf('=');
      const name = pair.slice(0, i), val = pair.slice(i + 1);
      if (/;\s*expires=Thu, 01 Jan 1970/i.test(sc) || val === '') jar.delete(name); else jar.set(name, val);
    }
    if (raw) return res;
    let data = null; try { data = await res.json(); } catch { /* empty */ }
    return { status: res.status, data, headers: res.headers };
  };
  return { get: (u, o) => call('GET', u, o), post: (u, o) => call('POST', u, o), del: (u, o) => call('DELETE', u, o), call, jar };
}

describe('SupplyWare portal API', () => {
  let tmp, server, base, db, store, stop, signer, adminPw, a, user, limits;

  before(async () => {
    tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'sw-portal-'));
    const cfg = readConfig({ DATA_DIR: tmp, WEB_DIR: path.join(tmp, 'nope'), HWID_RESET_COOLDOWN_HOURS: '24', ADMIN_PASSWORD: 'correct-horse-battery', PORT: '0' });
    db = openDatabase(cfg.dataDir);
    signer = loadOrCreateSigningKey(cfg.dataDir);
    ({ app: server, store, stop, limits } = createApp({ cfg, db, signer, log: () => {} }));
    adminPw = (await bootstrapAdmin(store, cfg)).password;
    await new Promise((resolve) => { server = server.listen(0, '127.0.0.1', resolve); });
    base = `http://127.0.0.1:${server.address().port}`;
    a = client(base); user = client(base);
  });
  after(async () => { stop(); await new Promise((r) => server.close(r)); db.close(); fs.rmSync(tmp, { recursive: true, force: true }); });

  it('compares versions', () => {
    assert.ok(compareVersions('1.10.0', '1.9.9') > 0);
    assert.ok(compareVersions('1.0.0', '1.0.0-beta.2') > 0);
    assert.equal(compareVersions('2.0', '2.0.0'), 0);
  });

  let keys; let rel;

  it('rejects bad admin credentials and accepts the real one', async () => {
    assert.equal((await client(base).post('/api/admin/login', { json: { username: 'admin', password: 'nope-nope-nope' } })).status, 401);
    assert.equal((await client(base).get('/api/admin/licenses')).status, 401);
    const ok = await a.post('/api/admin/login', { json: { username: 'admin', password: adminPw } });
    assert.equal(ok.status, 200);
    assert.equal((await a.get('/api/admin/me')).data.username, 'admin');
  });

  it('generates licenses on the server', async () => {
    const res = await a.post('/api/admin/licenses', { json: { prefix: 'rr', count: 3, durationDays: 30 } });
    assert.equal(res.status, 201);
    keys = res.data.keys;
    assert.equal(keys.length, 3);
    assert.match(keys[0], /^RR-[A-Z2-9]{4}-[A-Z2-9]{4}-[A-Z2-9]{4}$/);
    const life = await a.post('/api/admin/licenses', { json: { prefix: '', count: 1, durationDays: 0 } });
    keys.push(life.data.keys[0]);
    assert.equal((await a.post('/api/admin/licenses', { json: { prefix: '', count: 0, durationDays: 1 } })).status, 400);
  });

  it('registers a customer with a license and refuses reuse', async () => {
    assert.equal((await client(base).post('/api/auth/register', { json: { username: 'ab', password: 'longenough1', license: keys[0] } })).status, 400);
    assert.equal((await client(base).post('/api/auth/register', { json: { username: 'nightowl', password: 'short', license: keys[0] } })).status, 400);
    assert.equal((await client(base).post('/api/auth/register', { json: { username: 'nightowl', password: 'longenough1', license: 'NOPE-NOPE-NOPE' } })).status, 400);
    const res = await user.post('/api/auth/register', { json: { username: 'nightowl', password: 'longenough1', license: keys[0].toLowerCase() } });
    assert.equal(res.status, 201);
    assert.equal(res.data.licenses[0].status, 'active');
    assert.ok(res.data.licenses[0].expiresAt > Date.now());
    assert.equal(res.data.hwid, null);
    assert.equal(res.data.passHash, undefined);
    assert.equal((await client(base).post('/api/auth/register', { json: { username: 'second', password: 'longenough1', license: keys[0] } })).status, 409);
    assert.equal((await client(base).post('/api/auth/register', { json: { username: 'NIGHTOWL', password: 'longenough1', license: keys[1] } })).status, 409);
    assert.equal((await user.get('/api/auth/me')).data.username, 'nightowl');
  });

  it('logs in, logs out and rate-limits failures', async () => {
    const c = client(base);
    assert.equal((await c.post('/api/auth/login', { json: { username: 'nightowl', password: 'wrong-password' } })).status, 401);
    const ok = await c.post('/api/auth/login', { json: { username: 'nightowl', password: 'longenough1' } });
    assert.equal(ok.status, 200);
    assert.equal((await c.get('/api/auth/me')).status, 200);
    await c.post('/api/auth/logout');
    assert.equal((await c.get('/api/auth/me')).status, 401);
    const bf = client(base);
    let last;
    for (let i = 0; i < 12; i++) last = await bf.post('/api/auth/login', { json: { username: 'ghost', password: 'whatever-pw' } });
    assert.equal(last.status, 429);
    limits.login.hits.clear(); // all tests share 127.0.0.1
  });

  it('blocks cross-origin writes and non-JSON bodies', async () => {
    const res = await client(base).post('/api/auth/login', { json: { username: 'x', password: 'y' }, headers: { origin: 'https://evil.example' } });
    assert.equal(res.status, 403);
    const res2 = await client(base).post('/api/auth/login', { body: 'username=x', headers: { 'content-type': 'text/plain' } });
    assert.equal(res2.status, 415);
  });

  it('uploads a release, hashes and signs it', async () => {
    const file = crypto.randomBytes(5000);
    const q = new URLSearchParams({ version: '1.2.0', channel: 'stable', fileName: 'Loader.exe', notes: 'First\nSecond' });
    const res = await a.post(`/api/admin/releases/upload?${q}`, { body: file, headers: { 'content-type': 'application/octet-stream' } });
    assert.equal(res.status, 201, JSON.stringify(res.data));
    rel = res.data;
    assert.equal(rel.sha256, crypto.createHash('sha256').update(file).digest('hex'));
    assert.equal(rel.sizeBytes, 5000);
    assert.ok(rel.signed && rel.hosted);
    assert.ok(signer.verify(releaseMessage({ version: '1.2.0', sha256: rel.sha256, size: 5000 }), rel.signature));
    rel.bytes = file;
    const dup = await a.post(`/api/admin/releases/upload?${q}`, { body: file, headers: { 'content-type': 'application/octet-stream' } });
    assert.equal(dup.status, 409);
    assert.equal((await client(base).post(`/api/admin/releases/upload?${q}`, { body: file, headers: { 'content-type': 'application/octet-stream' } })).status, 401);
    const bad = await a.post('/api/admin/releases/upload?version=1.3.0&fileName=..%2Fevil.exe', { body: file, headers: { 'content-type': 'application/octet-stream' } });
    assert.equal(bad.status, 400);
  });

  it('serves the download through a signed, expiring link', async () => {
    const list = (await user.get('/api/releases')).data;
    assert.equal(list[0].version, '1.2.0');
    assert.equal(list[0].url, undefined);
    assert.equal(list[0].hasFile, true);
    assert.equal((await client(base).post('/api/account/download')).status, 401);
    const d = await user.post('/api/account/download');
    assert.equal(d.status, 200);
    assert.match(d.data.url, /^\/dl\//);
    const res = await fetch(base + d.data.url);
    assert.equal(res.status, 200);
    assert.deepEqual(Buffer.from(await res.arrayBuffer()), rel.bytes);
    assert.equal(res.headers.get('x-content-sha256'), rel.sha256);
    assert.equal((await fetch(base + d.data.url.slice(0, -2) + 'xx')).status, 404);
  });

  let loaderToken;
  const HW = 'HW-0123456789ABCDEF';
  it('authenticates the loader, binds the HWID and rejects a different PC', async () => {
    const l = client(base);
    assert.equal((await l.post('/api/loader/auth', { json: { username: 'nightowl', password: 'longenough1', hwid: 'short' } })).status, 400);
    assert.equal((await l.post('/api/loader/auth', { json: { username: 'nightowl', password: 'nope-nope', hwid: HW } })).status, 401);
    const ok = await l.post('/api/loader/auth', { json: { username: 'nightowl', password: 'longenough1', hwid: HW, version: '1.0.0' } });
    assert.equal(ok.status, 200, JSON.stringify(ok.data));
    loaderToken = ok.data.token;
    assert.ok(ok.data.license.expiresAt > Date.now());
    assert.equal((await user.get('/api/auth/me')).data.hwid, HW);
    const other = await l.post('/api/loader/auth', { json: { username: 'nightowl', password: 'longenough1', hwid: 'HW-OTHERPC-000000' } });
    assert.equal(other.status, 403);
    assert.match(other.data.error, /HWID mismatch/);
    const again = await l.post('/api/loader/auth', { json: { username: 'nightowl', password: 'longenough1', hwid: HW } });
    assert.equal(again.status, 200);
  });

  it('offers a signed update to the loader and verifies with the public key only', async () => {
    const h = { authorization: `Bearer ${loaderToken}` };
    assert.equal((await client(base).get('/api/loader/update')).status, 401);
    const chk = await client(base).get('/api/loader/check', { headers: h });
    assert.equal(chk.data.valid, true);
    const none = await client(base).get('/api/loader/update?current=1.2.0', { headers: h });
    assert.equal(none.data.updateAvailable, false);
    const upd = await client(base).get('/api/loader/update?current=1.0.0&channel=stable', { headers: h });
    assert.equal(upd.status, 200);
    assert.equal(upd.data.updateAvailable, true);
    const L = upd.data.latest;
    assert.equal(L.version, '1.2.0');
    assert.equal(L.size, 5000);

    // What the loader does: public key from hex -> verify signature over the canonical message -> download -> compare hash.
    const pubHex = (await client(base).get('/api/update-key')).data.publicKeyHex;
    const spki = Buffer.concat([Buffer.from('302a300506032b6570032100', 'hex'), Buffer.from(pubHex, 'hex')]);
    const pub = crypto.createPublicKey({ key: spki, format: 'der', type: 'spki' });
    const msg = `supplyware-release-v1\n${L.version}\n${L.sha256}\n${L.size}`;
    assert.ok(crypto.verify(null, Buffer.from(msg), pub, Buffer.from(L.signature, 'base64')));
    assert.equal(crypto.verify(null, Buffer.from(msg + 'x'), pub, Buffer.from(L.signature, 'base64')), false);
    const bin = Buffer.from(await (await fetch(L.url)).arrayBuffer());
    assert.equal(crypto.createHash('sha256').update(bin).digest('hex'), L.sha256);
    assert.equal((await client(base).get('/api/loader/update?channel=gold', { headers: h })).status, 400);
  });

  it('keeps unsigned external releases away from the loader', async () => {
    const r = await a.post('/api/admin/releases', { json: { version: '9.0.0', channel: 'stable', fileName: 'x.exe', url: 'https://cdn.example.com/x.exe', size: '4.2 MB', sha256: '', notes: '' } });
    assert.equal(r.status, 201);
    assert.equal(r.data.signed, false);
    const upd = await client(base).get('/api/loader/update?current=1.0.0', { headers: { authorization: `Bearer ${loaderToken}` } });
    assert.equal(upd.data.latest.version, '1.2.0');
    assert.equal((await a.post('/api/admin/releases', { json: { version: '9.0.1', channel: 'stable', fileName: 'x.exe', url: 'http://insecure', size: '', sha256: '', notes: '' } })).status, 400);
    await a.del(`/api/admin/releases/${r.data.id}`);
  });

  it('limits HWID resets and invalidates loader tokens', async () => {
    const r1 = await user.post('/api/account/hwid-reset');
    assert.equal(r1.status, 200);
    assert.equal(r1.data.hwid, null);
    assert.equal((await client(base).get('/api/loader/check', { headers: { authorization: `Bearer ${loaderToken}` } })).status, 401);
    await client(base).post('/api/loader/auth', { json: { username: 'nightowl', password: 'longenough1', hwid: HW } });
    const r2 = await user.post('/api/account/hwid-reset');
    assert.equal(r2.status, 429);
  });

  it('applies the blacklist to loader, web and downloads', async () => {
    const e = await a.post('/api/admin/blacklist', { json: { type: 'hwid', value: HW, reason: 'test' } });
    assert.equal(e.status, 201);
    assert.equal((await a.post('/api/admin/blacklist', { json: { type: 'hwid', value: HW.toLowerCase(), reason: 'dup' } })).status, 409);
    assert.equal((await client(base).post('/api/loader/auth', { json: { username: 'nightowl', password: 'longenough1', hwid: HW } })).status, 403);
    assert.equal((await user.post('/api/account/download')).status, 401); // sessions of the affected account are revoked
    assert.equal((await user.post('/api/auth/login', { json: { username: 'nightowl', password: 'longenough1' } })).status, 403);
    await a.del(`/api/admin/blacklist/${e.data.id}`);
    assert.equal((await user.post('/api/auth/login', { json: { username: 'nightowl', password: 'longenough1' } })).status, 200);
    assert.equal((await user.post('/api/account/download')).status, 200);
    assert.equal((await a.post('/api/admin/blacklist', { json: { type: 'ip', value: 'not-an-ip', reason: '' } })).status, 400);
  });

  it('stops the loader when the license expires', async () => {
    const t = (await client(base).post('/api/loader/auth', { json: { username: 'nightowl', password: 'longenough1', hwid: HW } })).data.token;
    db.prepare('UPDATE licenses SET expires_at = ? WHERE key = ?').run(Date.now() - 1000, keys[0]);
    const res = await client(base).get('/api/loader/check', { headers: { authorization: `Bearer ${t}` } });
    assert.equal(res.status, 403);
    assert.equal((await user.post('/api/account/download')).status, 403);
    // redeeming a fresh (lifetime) key restores access
    const re = await user.post('/api/account/licenses', { json: { license: keys[3] } });
    assert.equal(re.status, 200);
    assert.equal((await client(base).get('/api/loader/check', { headers: { authorization: `Bearer ${t}` } })).data.licenseExpiresAt, null);
  });

  it('exposes activity, users, ips and licenses to the admin only', async () => {
    const [ev, users, ips, lic] = await Promise.all(['events', 'users', 'ips', 'licenses'].map((x) => a.get(`/api/admin/${x}`)));
    assert.ok(ev.data.some((e) => e.type === 'register') && ev.data.some((e) => e.type === 'download'));
    assert.equal(users.data[0].username, 'nightowl');
    assert.ok(users.data[0].ipCount >= 1);
    assert.equal(ips.data[0].ip, '127.0.0.1');
    assert.ok(lic.data.find((l) => l.key === keys[0]).username === 'nightowl');
    assert.equal((await user.get('/api/admin/users')).status, 401);
    assert.equal((await user.get('/api/account/activity')).data.length > 3, true);
  });

  it('changes the password and drops other sessions', async () => {
    const other = client(base);
    await other.post('/api/auth/login', { json: { username: 'nightowl', password: 'longenough1' } });
    assert.equal((await user.post('/api/account/password', { json: { current: 'wrong-password', next: 'brandnewpass1' } })).status, 400);
    assert.equal((await user.post('/api/account/password', { json: { current: 'longenough1', next: 'brandnewpass1' } })).status, 200);
    assert.equal((await other.get('/api/auth/me')).status, 401);
    assert.equal((await user.get('/api/auth/me')).status, 200);
    assert.equal((await client(base).post('/api/auth/login', { json: { username: 'nightowl', password: 'brandnewpass1' } })).status, 200);
  });

  it('deletes a user and revokes the licenses', async () => {
    const id = (await user.get('/api/auth/me')).data.id;
    assert.equal((await a.del(`/api/admin/users/${id}`)).status, 200);
    assert.equal((await user.get('/api/auth/me')).status, 401);
    assert.equal((await client(base).post('/api/auth/login', { json: { username: 'nightowl', password: 'brandnewpass1' } })).status, 401);
    const lic = (await a.get('/api/admin/licenses')).data.find((l) => l.key === keys[3]);
    assert.equal(lic.status, 'revoked');
  });
});
