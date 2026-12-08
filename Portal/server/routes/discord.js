import express from 'express';
import { HttpError, bad, conflict, str, wrap } from '../lib/http.js';

const API = 'https://discord.com/api/v10';

async function discordJson(url, init) {
  const res = await fetch(url, { ...init, signal: AbortSignal.timeout(10000) });
  let data = null;
  try { data = await res.json(); } catch { /* empty */ }
  return { ok: res.ok, status: res.status, data };
}

export function discordRoutes(c) {
  const { cfg, store, limits, ctxOf, requireUser } = c;
  const d = cfg.discord;
  const r = express.Router();
  r.use(requireUser);

  /** Exchanges the OAuth2 code for a token (server side, client secret stays here) and stores the Discord identity. */
  r.post('/callback', wrap(async (req, res) => {
    const ctx = ctxOf(req);
    if (!d.clientId || !d.clientSecret) throw new HttpError(501, 'Discord linking is not configured on this server.');
    if (!limits.discord.hit(ctx.ip)) throw new HttpError(429, 'Too many attempts. Please try again later.');
    const code = str(req.body, 'code', { max: 200, min: 1 });
    str(req.body, 'state', { max: 200, min: 1 }); // state is verified by the browser against its own sessionStorage
    const redirectUri = d.redirectUri || `${cfg.publicUrl || `${req.protocol}://${req.get('host')}`}/panel`;

    const tok = await discordJson(`${API}/oauth2/token`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body: new URLSearchParams({ client_id: d.clientId, client_secret: d.clientSecret, grant_type: 'authorization_code', code, redirect_uri: redirectUri }),
    });
    if (!tok.ok || !tok.data?.access_token) throw bad('Discord rejected the authorisation code. Please try connecting again.');
    const me = await discordJson(`${API}/users/@me`, { headers: { Authorization: `Bearer ${tok.data.access_token}` } });
    if (!me.ok || !me.data?.id || !/^\d{5,25}$/.test(String(me.data.id))) throw bad('Could not read your Discord profile.');

    const profile = {
      id: String(me.data.id), username: String(me.data.username || '').slice(0, 64),
      globalName: me.data.global_name ? String(me.data.global_name).slice(0, 64) : undefined,
      avatar: me.data.avatar && /^[a-z0-9_]{1,64}$/i.test(me.data.avatar) ? me.data.avatar : null, linkedAt: Date.now(),
    };
    const taken = store.sql('SELECT id FROM users WHERE discord_id = ? AND id <> ?').get(profile.id, req.user.id);
    if (taken) throw conflict('This Discord account is already linked to another customer account.');
    store.tx(() => {
      store.sql('UPDATE users SET discord_id = ?, discord_json = ? WHERE id = ?').run(profile.id, JSON.stringify(profile), req.user.id);
      store.logEvent('discord_link', ctx, { user: req.user, meta: profile.username });
    });
    await grantCustomerRole(profile.id).catch(() => {});
    res.json(store.toUser(store.userById(req.user.id)));
  }));

  r.delete('/', wrap(async (req, res) => {
    const ctx = ctxOf(req);
    const previous = req.user.discord_id;
    store.tx(() => {
      store.sql('UPDATE users SET discord_id = NULL, discord_json = NULL WHERE id = ?').run(req.user.id);
      store.logEvent('discord_unlink', ctx, { user: req.user });
    });
    if (previous) await revokeCustomerRole(previous).catch(() => {});
    res.json(store.toUser(store.userById(req.user.id)));
  }));

  /* Optional: customer role through your bot. Needs DISCORD_BOT_TOKEN, DISCORD_GUILD_ID and DISCORD_CUSTOMER_ROLE_ID,
     and the member must already be on the server. Failures are ignored; linking itself still succeeds. */
  const roleUrl = (id) => `${API}/guilds/${d.guildId}/members/${id}/roles/${d.customerRoleId}`;
  const roleReady = () => d.botToken && d.guildId && d.customerRoleId;
  const grantCustomerRole = async (id) => { if (roleReady()) await discordJson(roleUrl(id), { method: 'PUT', headers: { Authorization: `Bot ${d.botToken}` } }); };
  const revokeCustomerRole = async (id) => { if (roleReady()) await discordJson(roleUrl(id), { method: 'DELETE', headers: { Authorization: `Bot ${d.botToken}` } }); };

  return r;
}
