import fs from 'node:fs';
import path from 'node:path';
import { DatabaseSync } from 'node:sqlite';

/* Schema version is tracked in PRAGMA user_version; add new steps to MIGRATIONS only. */
const MIGRATIONS = [
  `
  CREATE TABLE users (
    id            TEXT PRIMARY KEY,
    username      TEXT NOT NULL UNIQUE COLLATE NOCASE,
    pass_hash     TEXT NOT NULL,
    created_at    INTEGER NOT NULL,
    last_login    INTEGER,
    last_ip       TEXT,
    hwid          TEXT,
    hwid_reset_at INTEGER,
    discord_id    TEXT UNIQUE,
    discord_json  TEXT
  );
  CREATE TABLE licenses (
    key           TEXT PRIMARY KEY,
    duration_days INTEGER NOT NULL,
    status        TEXT NOT NULL CHECK (status IN ('unused','active','revoked')),
    created_at    INTEGER NOT NULL,
    activated_at  INTEGER,
    expires_at    INTEGER,
    user_id       TEXT REFERENCES users(id) ON DELETE SET NULL
  );
  CREATE INDEX licenses_user ON licenses(user_id);
  CREATE TABLE sessions (
    token_hash TEXT PRIMARY KEY,
    kind       TEXT NOT NULL CHECK (kind IN ('web','admin','loader')),
    subject    TEXT NOT NULL,
    created_at INTEGER NOT NULL,
    expires_at INTEGER NOT NULL,
    ip         TEXT
  );
  CREATE INDEX sessions_subject ON sessions(kind, subject);
  CREATE INDEX sessions_expiry ON sessions(expires_at);
  CREATE TABLE admins (
    username   TEXT PRIMARY KEY COLLATE NOCASE,
    pass_hash  TEXT NOT NULL,
    created_at INTEGER NOT NULL
  );
  CREATE TABLE blacklist (
    id         TEXT PRIMARY KEY,
    type       TEXT NOT NULL CHECK (type IN ('user','license','hwid','ip')),
    value      TEXT NOT NULL COLLATE NOCASE,
    reason     TEXT,
    created_at INTEGER NOT NULL,
    UNIQUE (type, value)
  );
  CREATE TABLE events (
    id         TEXT PRIMARY KEY,
    type       TEXT NOT NULL,
    user_id    TEXT,
    username   TEXT,
    ip         TEXT,
    ua         TEXT,
    created_at INTEGER NOT NULL,
    meta       TEXT
  );
  CREATE INDEX events_time ON events(created_at DESC);
  CREATE INDEX events_user ON events(user_id, created_at DESC);
  CREATE INDEX events_ip ON events(ip);
  CREATE TABLE releases (
    id          TEXT PRIMARY KEY,
    version     TEXT NOT NULL UNIQUE,
    channel     TEXT NOT NULL CHECK (channel IN ('stable','beta')),
    file_name   TEXT NOT NULL,
    url         TEXT,
    stored_file TEXT,
    size_bytes  INTEGER,
    sha256      TEXT,
    signature   TEXT,
    notes       TEXT,
    created_at  INTEGER NOT NULL
  );
  CREATE TABLE kv (key TEXT PRIMARY KEY, value TEXT NOT NULL);
  `,
];

export function openDatabase(dataDir) {
  fs.mkdirSync(dataDir, { recursive: true });
  const file = path.join(dataDir, 'portal.db');
  const db = new DatabaseSync(file);
  db.exec('PRAGMA journal_mode = WAL; PRAGMA foreign_keys = ON; PRAGMA busy_timeout = 5000; PRAGMA synchronous = NORMAL;');
  const current = db.prepare('PRAGMA user_version').get().user_version;
  if (current > MIGRATIONS.length) throw new Error(`Database schema v${current} is newer than this server (v${MIGRATIONS.length}).`);
  for (let v = current; v < MIGRATIONS.length; v++) {
    db.exec('BEGIN');
    try { db.exec(MIGRATIONS[v]); db.exec(`PRAGMA user_version = ${v + 1}`); db.exec('COMMIT'); }
    catch (err) { db.exec('ROLLBACK'); throw err; }
  }
  return db;
}

/** Runs fn inside a transaction; rolls back on any throw. */
export function tx(db, fn) {
  db.exec('BEGIN IMMEDIATE');
  try { const out = fn(); db.exec('COMMIT'); return out; }
  catch (err) { db.exec('ROLLBACK'); throw err; }
}
