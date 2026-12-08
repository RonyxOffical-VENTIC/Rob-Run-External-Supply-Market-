# SupplyWare Portal

Customer website, license/HWID backend and signed auto-update API for the SupplyWare loader, in one Node process.
No demo data: everything runs against a real SQLite database.

Customers buy a license at **SupplyMarket**, are sent here (`/panel?license=KEY` pre-fills registration), register,
link Discord, download the loader and manage their HWID. The loader signs in against the same backend and updates itself.

## Quick start (Windows)

Requirements: Node.js **22.13 or newer** (developed and tested on 24). No native modules, no database server.

```bat
start.bat
```

First start installs the dependencies, builds the website and starts the server on `http://127.0.0.1:8080`.
The admin password is printed **once** (or set `ADMIN_PASSWORD` in `.env` before the first start).
Admin panel: `/admin`. Change the password later with `npm run admin:password -- admin`.

Manual: `npm install`, `npm run build`, `npm start`. Tests: `npm test` (17 end-to-end checks against a temporary database).

Development: `npm run dev:server` and `npm run dev:web` (site on `http://localhost:3000`, API proxied to `:8080`).

## Layout

| Path | Purpose |
|---|---|
| `server/` | Express API, SQLite schema, sessions, rate limits, signing |
| `web/` | The Vite/React website (built into `web/dist`, served by the server) |
| `tools/loader-client.mjs` | Reference implementation of the loader protocol (sign in, check, verify signature, download) |
| `test/` | End-to-end tests |
| `data/` | Created at runtime: `portal.db`, `releases/`, `update-signing.pem`. **Back this up. Never commit it.** |

## Configuration (`.env`, see `.env.example`)

Most important: `PUBLIC_URL`, `TRUST_PROXY=1` behind a reverse proxy (so IP tracking sees the real client IP),
`COOKIE_SECURE=1` once HTTPS is on, `STORE_URL` (shows "Buy a license"), `DISCORD_*`. Values like the Discord client ID and the
store link are served to the website at runtime through `/config.js`, so changing them needs a restart but no rebuild.

## Customer flow

1. Admin generates keys (`/admin` → Generator). Keys are created on the server with a CSPRNG.
2. The store redirects the buyer to `https://<site>/panel?license=<KEY>` → registration form with the key filled in.
3. Register → license activates, duration starts. Sign in / password change / HWID reset / Discord link in the panel.
4. Downloads: newest **stable** release through a signed link that expires after `DOWNLOAD_LINK_SECONDS` (default 5 min).
   License, blacklist and account state are re-checked when the file is fetched.

HWID reset is limited by `HWID_RESET_COOLDOWN_HOURS` (default 24). IPs are recorded server-side only (events are deleted after `EVENT_RETENTION_DAYS`, default 90).

## Releases and auto-update

Admin → Releases → **Upload file**: the server streams the file to `data/releases`, computes SHA-256 and size and signs the release
with an **ed25519** key (`data/update-signing.pem`, created on first start). *External URL* releases are signed only if you give the
SHA-256 **and exact size in bytes**; unsigned releases are never offered to the loader.

Public key (embed it in the loader build): printed at server start, `npm run admin:key`, `GET /api/update-key`, and shown in Admin → Loader Integration.
**Keep a backup of `update-signing.pem`.** If it is lost, every loader must be rebuilt with a new public key.

### Loader API

All bodies are JSON. Errors are `{ "error": "message" }` with a non-2xx status (401 bad credentials/token, 403 license/blacklist/HWID, 429 rate limit).

| Call | Purpose |
|---|---|
| `POST /api/loader/auth` `{ username, password, hwid, version? }` | Returns `{ token, expiresAt, username, license: { expiresAt \| null } }`. First successful call **binds the HWID**; a different PC gets 403 `HWID mismatch`. Token lifetime `LOADER_TOKEN_MINUTES`. |
| `GET /api/loader/check` + `Authorization: Bearer <token>` | `{ valid, licenseExpiresAt }`. Call periodically; 401/403 means stop. |
| `GET /api/loader/update?channel=stable\|beta&current=1.0.0` + Bearer | `{ updateAvailable, latest: { version, size, sha256, signature, notes, url, urlExpiresAt } }` |
| `GET /api/update-key` | `{ publicKeyHex }` (for tooling; the loader must pin the key at build time) |
| `GET /api/status` | Health check |

**HWID** is an opaque string the loader builds, 8–128 characters of `A-Z a-z 0-9 : _ . -`. Use something stable such as the hex of a hash of hardware identifiers.

**Verifying an update (required):** the signature is ed25519 over this exact UTF-8 string, base64 in `signature`:

```
supplyware-release-v1\n<version>\n<sha256 lowercase hex>\n<size in bytes>
```

Verify the signature with the pinned public key, download `url`, check the size and the SHA-256, only then replace the loader.
`tools/loader-client.mjs` does exactly this and is the reference to port.

## Security notes

- Passwords: scrypt (N=32768). Sessions: random 256-bit tokens, only their SHA-256 is stored; HttpOnly + SameSite=Lax cookies.
- Rate limits per IP: 10 failed sign-ins / 15 min (website and loader share the counter), 5 failed admin sign-ins / 15 min, 10 registrations / hour.
- Writes with a foreign `Origin` are rejected; JSON-only bodies; strict CSP (`script-src 'self'`).
- Blacklist (user, license, HWID, IP) is enforced on sign-in, downloads, loader auth and every loader call; it also ends active sessions.
- Run behind HTTPS (Caddy, nginx or Cloudflare) with `TRUST_PROXY=1` and `COOKIE_SECURE=1`. Do not expose the Node port directly.
- Back up `data/` (the SQLite file is in WAL mode: copy while stopped, or use `sqlite3 .backup`).

## Not done / needs your input

- The native loader (`SupplyWare.RobRun.exe`) is **not modified**: its sources in this repository contain no license or update client. It has to call the API above.
- Discord OAuth and the optional customer-role grant are implemented but have **not been tested against Discord** (needs your application's client ID/secret and redirect URI `https://<site>/panel`).
- The store has to redirect to `/panel?license=KEY` after checkout and the store address has to be put into `STORE_URL`.
