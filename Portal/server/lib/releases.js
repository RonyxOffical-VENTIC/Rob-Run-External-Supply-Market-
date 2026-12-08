import { conflict, } from './http.js';
import { uuid } from './security.js';
import { releaseMessage } from './signing.js';

/**
 * Inserts a release. It is signed (ed25519) only when both the SHA-256 and the exact byte size are known,
 * because the loader verifies the signature over exactly those values.
 */
export function insertRelease(store, signer, { version, channel, fileName, url, storedFile, size, sha256, notes }) {
  const id = uuid(), now = Date.now();
  const signature = sha256 && size ? signer.sign(releaseMessage({ version, sha256, size })) : null;
  try {
    store.sql('INSERT INTO releases(id, version, channel, file_name, url, stored_file, size_bytes, sha256, signature, notes, created_at) VALUES (?,?,?,?,?,?,?,?,?,?,?)')
      .run(id, version, channel, fileName, url || null, storedFile, size, sha256 || null, signature, notes || null, now);
  } catch (err) {
    if (/UNIQUE/i.test(String(err.message))) throw conflict('This version already exists.');
    throw err;
  }
  return store.releaseById(id);
}
