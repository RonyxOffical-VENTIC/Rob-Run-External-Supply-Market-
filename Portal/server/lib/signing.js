import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';

/*
 * Update signing (ed25519). The private key never leaves <DATA_DIR>/update-signing.pem.
 * The loader embeds the PUBLIC key and verifies every downloaded update against the signed message:
 *
 *   "supplyware-release-v1\n" + version + "\n" + sha256(hex, lowercase) + "\n" + sizeInBytes
 *
 * The signature is returned base64 (standard alphabet). Public key is the raw 32 bytes as hex.
 */
export const SIGNING_DOMAIN = 'supplyware-release-v1';
export const releaseMessage = ({ version, sha256, size }) => `${SIGNING_DOMAIN}\n${version}\n${String(sha256).toLowerCase()}\n${size}`;

export function loadOrCreateSigningKey(dataDir) {
  const file = path.join(dataDir, 'update-signing.pem');
  let privateKey;
  if (fs.existsSync(file)) {
    privateKey = crypto.createPrivateKey(fs.readFileSync(file, 'utf8'));
  } else {
    ({ privateKey } = crypto.generateKeyPairSync('ed25519'));
    fs.writeFileSync(file, privateKey.export({ type: 'pkcs8', format: 'pem' }), { mode: 0o600, flag: 'wx' });
  }
  if (privateKey.asymmetricKeyType !== 'ed25519') throw new Error('update-signing.pem is not an ed25519 key.');
  const publicKey = crypto.createPublicKey(privateKey);
  // SPKI DER for ed25519 = 12-byte prefix + 32-byte raw key
  const publicKeyHex = publicKey.export({ type: 'spki', format: 'der' }).subarray(12).toString('hex');
  return {
    publicKeyHex,
    sign: (message) => crypto.sign(null, Buffer.from(message, 'utf8'), privateKey).toString('base64'),
    verify: (message, signatureB64) => crypto.verify(null, Buffer.from(message, 'utf8'), publicKey, Buffer.from(signatureB64, 'base64')),
  };
}
