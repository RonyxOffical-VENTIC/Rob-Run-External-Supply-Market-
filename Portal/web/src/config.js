/* ==========================================================================
   SITE CONFIGURATION — everything you usually want to change lives here.
   ========================================================================== */

export const SITE = {
  brand: {
    name: 'SupplyWare',
    logoA: 'Supply',
    logoB: 'Ware',
    discordInvite: 'https://discord.gg/supplymarket',
    company: '[Company Name]',          // legal entity shown in Terms / Privacy
    address: '[Street, ZIP City, Country]',
  },

  // The store where licenses are sold. Customers buy there and are redirected to this site.
  // Leave url empty until the address is known: the "Buy a license" buttons stay hidden while it is empty.
  store: { name: 'SupplyMarket', url: '' },

  // Optional character renders (transparent PNG/WebP placed in /public), e.g. '/hero-character.png'.
  images: {
    heroCharacter: '',
    faqCharacter: '',
  },

  // License durations offered in the admin generator (days, 0 = lifetime).
  durations: [1, 7, 30, 90, 365, 0],

  // Customer panel → Downloads page. Adjust to what your loader really needs.
  loader: {
    requirements: [
      ['OS', 'Windows 10 / 11 (64-bit)'],
      ['Runtime', 'Microsoft Visual C++ Redistributable 2015–2022 (x64)'],
      ['Permissions', 'Run as administrator'],
      ['Network', 'Stable connection for license check'],
    ],
    setup: [
      ['Download', 'Download the latest loader from this page. Only download it here — never from third parties.'],
      ['Verify', 'Optionally compare the SHA-256 checksum shown below with the downloaded file.'],
      ['Install runtime', 'Install the Visual C++ Redistributable if it is missing on your PC.'],
      ['Start', 'Run the loader as administrator and sign in with your panel username and password.'],
      ['HWID binding', 'On the first start your license is bound to this PC. Changed hardware? Reset your HWID in Security.'],
    ],
    help: [
      ['The loader does not start', 'Make sure the Visual C++ Redistributable is installed and you started the loader as administrator.'],
      ['“HWID mismatch”', 'Your license is bound to a different PC. Reset your HWID under Security, then sign in again.'],
      ['“License expired”', 'Redeem a new license key under Licenses — the loader picks it up on the next start.'],
      ['Still stuck?', 'Open a ticket on our Discord. Include your username and the error message — never your password.'],
    ],
  },
};

/* ==========================================================================
   BACKEND CONNECTION
   The portal server (server/ in this repository) serves this site and the API under /api.
   Runtime values (Discord client ID, store link) come from /config.js, written by the server
   from its .env, so changing them never needs a rebuild.
   ========================================================================== */
const runtime = (typeof window !== 'undefined' && window.__SW_CONFIG__) || {};

export const API_CONFIG = {
  baseUrl: '/api',
  discord: {
    clientId: runtime.discordClientId || '',
    // Must exactly match a Redirect URI registered in the Discord Developer Portal.
    redirectUri: window.location.origin + '/panel',
    scopes: ['identify'],
  },
};

if (runtime.store && typeof runtime.store === 'object') Object.assign(SITE.store, runtime.store);
