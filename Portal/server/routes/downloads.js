import fs from 'node:fs';
import path from 'node:path';
import express from 'express';
import { clientIp, clientUA, notFound } from '../lib/http.js';
import { verifyDownloadToken } from '../lib/security.js';

/** GET /dl/:token — streams a hosted release to the holder of a valid, unexpired signed link. */
export function downloadRoutes(c) {
  const { cfg, store } = c;
  const r = express.Router();

  r.get('/:token', (req, res, next) => {
    const t = verifyDownloadToken(store.downloadSecret, req.params.token);
    if (!t) return next(notFound('This download link is invalid or has expired.'));
    const user = store.userById(t.userId);
    const rel = store.releaseById(t.releaseId);
    if (!user || !rel || !rel.stored_file) return next(notFound('This download is no longer available.'));
    // Re-check at download time: the license may have expired or the account been blocked meanwhile.
    if (!store.activeLicense(user.id) || store.userBlockReason(user, clientIp(req))) return next(notFound('This download is no longer available.'));

    const file = path.join(cfg.dataDir, 'releases', path.basename(rel.stored_file));
    let stat;
    try { stat = fs.statSync(file); } catch { return next(notFound('The release file is missing on the server.')); }
    const safeName = rel.file_name.replace(/[^A-Za-z0-9._ -]/g, '_');
    res.set({
      'Content-Type': 'application/octet-stream',
      'Content-Length': String(stat.size),
      'Content-Disposition': `attachment; filename="${safeName}"; filename*=UTF-8''${encodeURIComponent(rel.file_name)}`,
      'X-Content-SHA256': rel.sha256 || '',
      'Cache-Control': 'private, no-store',
    });
    const stream = fs.createReadStream(file);
    stream.on('error', (err) => { if (!res.headersSent) next(err); else res.destroy(err); });
    stream.pipe(res);
  });

  void clientUA;
  return r;
}
