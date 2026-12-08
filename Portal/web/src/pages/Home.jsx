import { useCallback, useEffect, useRef, useState } from 'react';
import { Link } from 'react-router-dom';
import Icon from '../lib/Icon.jsx';
import { SITE } from '../config.js';
import { startGlobe } from '../lib/effects.js';
import { PublicLayout } from '../components/Layout.jsx';
import { useReveal, useSpotlight } from '../components/ui.jsx';
import { HowItWorks, RotatingWord } from '../components/HowItWorks.jsx';

/* ---------- Christmas string lights (static; bulbs glow on hover) ---------- */
const BULB_COLORS = ['#ff4d5a', '#2fd17a', '#ffd66b', '#f4f8f5'];
const GARLAND = (() => {
  const W = 1440, STEP = 240, Y = 4, SAG = 52, bulbs = [], wires = [];
  let n = 0;
  for (let x = -60; x < W + STEP; x += STEP) {
    const x2 = x + STEP, cx = x + STEP / 2, cy = Y + SAG * 2;
    wires.push(`M${x} ${Y} Q${cx} ${cy} ${x2} ${Y}`);
    for (const t of [0.14, 0.32, 0.5, 0.68, 0.86]) {
      const u = 1 - t;
      const px = u * u * x + 2 * u * t * cx + t * t * x2, py = u * u * Y + 2 * u * t * cy + t * t * Y;
      const dx = 2 * u * (cx - x) + 2 * t * (x2 - cx), dy = 2 * u * (cy - Y) + 2 * t * (Y - cy);
      bulbs.push({ px, py, rot: (Math.atan2(dy, dx) * 180) / Math.PI * 0.5, c: BULB_COLORS[n++ % BULB_COLORS.length] });
    }
  }
  return { W, wires, bulbs };
})();

function Garland() {
  return (
    <div className="garland" aria-hidden="true">
      <svg viewBox={`0 0 ${GARLAND.W} 104`} preserveAspectRatio="xMidYMin slice">
        {GARLAND.wires.map((d) => <path key={d} className="wire" d={d} />)}
        {GARLAND.bulbs.map((b, i) => (
          <g key={i} transform={`translate(${b.px.toFixed(1)} ${b.py.toFixed(1)}) rotate(${b.rot.toFixed(1)})`}>
            <rect className="socket" x="-3" y="-1" width="6" height="7" rx="1.5" />
            <ellipse className="bulb" cx="0" cy="13" rx="5.2" ry="8" fill={b.c} style={{ '--c': b.c }} />
          </g>
        ))}
      </svg>
    </div>
  );
}

/* ---------- Hero background: aurora, brand art, floating 3D icons (idle until hover) ---------- */
const FLOATERS = ['discord', 'crown', 'key', 'rocket', 'shield', 'gift'];

function HeroBackground() {
  return (
    <div className="hero-layers" aria-hidden="true">
      <div className="aurora"><i /><i /><i /></div>
      <div className="hero-lines" />
      <div className="hero-art"><img src="/img/hero/agents.webp" srcSet="/img/hero/agents-1100.webp 1100w, /img/hero/agents.webp 2168w" sizes="(max-width: 900px) 190vw, 1700px" alt="" fetchpriority="high" decoding="async" /></div>
      <div className="snow" />
      <div className="hero-float">
        {FLOATERS.map((n, i) => <img key={n} className={`hf hf-${i + 1}`} src={`/img/3d/${n}.webp`} alt="" />)}
      </div>
    </div>
  );
}

/* ---------- Card that tilts toward the pointer ---------- */
function TiltCard({ className = '', wrapClass = '', style, children }) {
  const ref = useRef(null);
  const onMove = (e) => {
    const el = ref.current;
    if (!el || e.pointerType === 'touch' || window.matchMedia('(prefers-reduced-motion: reduce)').matches) return;
    const r = el.getBoundingClientRect();
    const px = (e.clientX - r.left) / r.width - .5, py = (e.clientY - r.top) / r.height - .5;
    el.style.setProperty('--rx', `${(-py * 14).toFixed(2)}deg`);
    el.style.setProperty('--ry', `${(px * 16).toFixed(2)}deg`);
    el.style.setProperty('--ix', `${(px * 6).toFixed(2)}px`);
    el.style.setProperty('--iy', `${(py * 6).toFixed(2)}px`);
    el.style.setProperty('--gx', `${((px + .5) * 100).toFixed(1)}%`);
    el.style.setProperty('--gy', `${((py + .5) * 100).toFixed(1)}%`);
    el.classList.add('tilting');
  };
  const onLeave = () => {
    const el = ref.current; if (!el) return;
    el.style.setProperty('--rx', '0deg'); el.style.setProperty('--ry', '0deg'); el.classList.remove('tilting');
  };
  return (
    <div className={`tilt-wrap ${wrapClass}`} style={style}>
      <div ref={ref} className={`card spot tilt-card ${className}`} onPointerMove={onMove} onPointerLeave={onLeave}>{children}<span className="tilt-glare" /></div>
    </div>
  );
}

/* ---------- three.js canvases (lazy loaded, 2D fallback) ---------- */
function useThreeScene(ref, start, fallback) {
  useEffect(() => {
    let cleanup = null, cancelled = false;
    import('../lib/three-scenes.js').then((m) => {
      if (cancelled || !ref.current) return;
      cleanup = m[start](ref.current) || (fallback ? fallback(ref.current) : null);
    }).catch(() => { if (!cancelled && fallback && ref.current) cleanup = fallback(ref.current); });
    return () => { cancelled = true; cleanup && cleanup(); };
  }, [ref, start, fallback]);
}

function Globe() {
  const ref = useRef(null);
  const [is3d, setIs3d] = useState(true);
  // A canvas that already has a WebGL context cannot give a 2D one, so the fallback remounts it
  const fallback = useCallback(() => { setIs3d(false); return null; }, []);
  useThreeScene(is3d ? ref : NO_REF, 'startGlobe3D', fallback);
  useEffect(() => (is3d ? undefined : startGlobe(ref.current)), [is3d]);
  return <canvas id="globe" key={is3d ? '3d' : '2d'} className={is3d ? 'globe-3d' : ''} ref={ref} title={is3d ? 'Hover to spin, drag to rotate' : undefined} />;
}
const NO_REF = { current: null };

const FAQS = [
  ['How do I create an account?', 'Open the customer panel, choose "Create account" and register with a username, a password and the license key you received.'],
  ['Where do I get a license key?', `Buy a license in the ${SITE.store.name} store. After checkout you are redirected to ${SITE.brand.name}, where you register and redeem it. Each key can be redeemed once and is then bound to your account.`],
  ['I changed my PC — what now?', 'Your license is bound to one hardware ID. You can reset it yourself in the customer panel under "Security".'],
  ['Why should I link my Discord account?', 'Linking Discord gives you the customer role on our server, access to private update channels and faster support because we can verify you instantly.'],
  ['Where do I download the loader?', 'Sign in to the customer panel and open "Downloads". You will find the latest version, a setup guide, system requirements and the changelog there. An active license is required.'],
  ['How do updates work?', 'Updates are delivered automatically through the loader. Release notes are posted in the panel changelog and on our Discord.'],
];

function Faq() {
  const [open, setOpen] = useState(-1);
  return (
    <div className="faq">
      {FAQS.map(([q, a], i) => (
        <div key={q} className={`card faq-item reveal ${open === i ? 'open' : ''}`} style={{ '--d': `${i * 0.05}s` }}>
          <button className="faq-q" aria-expanded={open === i} onClick={() => setOpen(open === i ? -1 : i)}>{q}<span className="pm" /></button>
          <div className="faq-a"><div><p>{a}</p></div></div>
        </div>
      ))}
    </div>
  );
}

const PANEL_FEATURES = [
  ['key', 'License overview', 'See every license on your account with status, activation and expiry date.'],
  ['cube', 'Downloads & setup', 'Latest loader, step-by-step setup guide, requirements and changelog.'],
  ['clock', 'Self-service HWID reset', 'Switched hardware? Reset your HWID yourself — no ticket needed.'],
  ['discord', 'Discord linking', 'Connect Discord via OAuth2 to unlock your customer role and priority support.'],
];

const WHY = [
  ['crown', 'Guaranteed quality', 'Every release is tested by our team before it reaches you — and after every game update.'],
  ['rocket', 'Instant access', 'Redeem your license and you are ready to go — automated, day and night.'],
  ['headphone', 'Live support', 'Real people on Discord around the clock. We help you set up and stay up to date.', true],
  ['shield', 'Secure by design', 'Hardware-bound licenses and a private customer panel for every account.'],
];

const BAND = ['Licenses', 'Downloads', 'HWID reset', 'Discord', 'Updates', 'Support'];

export default function Home() {
  useReveal([]);
  useSpotlight();
  const { images, brand, store } = SITE;
  return (
    <PublicLayout>
      {/* ================= HERO ================= */}
      <section className="hero" id="top">
        <HeroBackground />
        <Garland />
        <div className="container">
          <div className="pill-badge blur-in" style={{ '--d': '.05s' }}><b>Holiday</b> 🎄 Merry Christmas from the {brand.name} team</div>
          <h1>
            <span className="line blur-in" style={{ '--d': '.1s' }}>One panel for your</span>
            <span className="line blur-in" style={{ '--d': '.22s' }}><RotatingWord /></span>
            <span className="line blur-in" style={{ '--d': '.34s' }}>at {brand.name}.</span>
          </h1>
          <p className="lead blur-in" style={{ '--d': '.45s' }}>Your account, your licenses and your loader — managed in one place. Buy at {store.name}, get sent here and be set up in seconds.</p>
          <div className="hero-cta blur-in" style={{ '--d': '.55s' }}>
            {store.url && <a href={store.url} target="_blank" rel="noopener noreferrer" className="btn btn-lg btn-primary">Buy a license <span className="arrow">→</span></a>}
            <Link to="/panel" className={`btn btn-lg ${store.url ? 'btn-ghost' : 'btn-primary'}`}>Open customer panel {!store.url && <span className="arrow">→</span>}</Link>
            <a href={brand.discordInvite} target="_blank" rel="noopener noreferrer" className="btn btn-lg btn-ghost"><Icon name="discord" /> Join our Discord</a>
          </div>
          <ul className="hero-trust blur-in" style={{ '--d': '.65s' }}>
            <li>Instant access</li><li>HWID self-service</li><li>24/7 Discord support</li>
          </ul>
        </div>
      </section>

      {/* ================= MARQUEE ================= */}
      <div className="band" aria-hidden="true">
        <div className="band-track">
          {[0, 1].map((k) => BAND.map((w, i) => <span key={`${k}-${w}`} className={i % 2 ? 'serif' : ''}>{w}<em>✦</em></span>))}
        </div>
      </div>

      {/* ================= WHY US (bento) ================= */}
      <section id="features">
        <div className="container">
          <div className="section-head split">
            <div className="reveal">
              <span className="eyebrow">Why {brand.name}</span>
              <h2>Built on <span className="accent">trust</span>, delivered in seconds.</h2>
            </div>
            <p className="reveal" style={{ '--d': '.1s' }}>Every release is tested before it reaches you. Redeem, download, launch — it really is that simple.</p>
          </div>
          <div className="bento">
            {WHY.map(([img, t, d, live], i) => (
              <div key={t} className="card spot b-card reveal" style={{ '--d': `${i * 0.08}s` }}>
                {live && <span className="live-dot">Online</span>}
                <div className="b-stage"><img className="cut-img" src={`/img/3d/${img}.webp`} alt="" loading="lazy" /></div>
                <h3>{t}</h3><p>{d}</p>
              </div>
            ))}
          </div>
        </div>
      </section>

      {/* ================= HOW IT WORKS ================= */}
      <HowItWorks />

      {/* ================= PANEL FEATURES ================= */}
      <section style={{ paddingTop: 20 }}>
        <div className="container">
          <div className="section-head center reveal">
            <span className="eyebrow">Customer panel</span>
            <h2>Everything in <span className="accent">one place</span></h2>
            <p>Manage your account without waiting for support — everything you need is one click away.</p>
          </div>
          <div className="panel-features">
            {PANEL_FEATURES.map(([img, t, d], i) => (
              <TiltCard key={t} className="pf-card" wrapClass="reveal" style={{ '--d': `${i * 0.08}s` }}>
                <div className="pf-art"><img className="cut-img" src={`/img/3d/${img}.webp`} alt="" loading="lazy" /></div>
                <h3>{t}</h3><p>{d}</p>
              </TiltCard>
            ))}
          </div>
        </div>
      </section>

      {/* ================= STATEMENT ================= */}
      <div className="container">
        <div className="statement reveal">
          <p><b>Ready to get started?</b> Create your account with your license key and link Discord to unlock everything.</p>
          <div className="st-actions">
            <Link to="/panel#register" className="btn btn-primary">Create account</Link>
            <Link to="/panel" className="btn btn-ghost">Sign in</Link>
          </div>
          <img src="/logo-mark.svg" alt="" />
        </div>
      </div>

      {/* ================= COMMUNITY ================= */}
      <section className="community" id="community">
        <div className="container">
          <p className="big reveal"><b>A worldwide community.</b> Connect with players everywhere, get help from our team and never miss a release.</p>
          <a href={brand.discordInvite} target="_blank" rel="noopener noreferrer" className="btn btn-primary reveal"><Icon name="discord" /> Join our Discord</a>
        </div>
        <div className="globe-wrap">
          <Globe />
          <div className="g-card" style={{ left: '14%', top: 120 }}><span className="ic"><Icon name="users" /></span><div><b>Community</b><span>Discord server</span></div></div>
          <div className="g-card" style={{ right: '15%', top: 70, animationDelay: '-2s' }}><span className="ic"><Icon name="refresh" /></span><div><b>Update shipped</b><span>Release notes in Discord</span></div></div>
          <div className="g-card" style={{ left: '44%', top: 260, animationDelay: '-4s' }}><span className="ic"><Icon name="headset" /></span><div><b>Support online</b><span>24/7 Discord tickets</span></div></div>
        </div>
      </section>

      {/* ================= FAQ ================= */}
      <section className="block" id="faq">
        <div className="container">
          <div className="faq-head reveal">
            <img src="/logo-mark.svg" alt="" />
            <h2>FAQ</h2>
            <p>{brand.name}</p>
          </div>
          <div className="faq-layout">
            <div className="faq-art reveal">
              {images.faqCharacter ? <img className="big" src={images.faqCharacter} alt="" /> : (
                <div className="card help-card">
                  <div className="hc-head"><img src="/logo-mark.svg" alt="" /><div><b>Need help?</b><span>We usually answer within minutes.</span></div></div>
                  <div className="hc-rows">
                    <a href={brand.discordInvite} target="_blank" rel="noopener noreferrer"><span className="ic"><Icon name="discord" /></span><div><b>Discord tickets</b><span>Live support from our team</span></div><Icon name="arrow" /></a>
                    <Link to="/panel#downloads"><span className="ic"><Icon name="download" /></span><div><b>Downloads & setup</b><span>Loader, guide and changelog</span></div><Icon name="arrow" /></Link>
                    <Link to="/panel#security"><span className="ic"><Icon name="refresh" /></span><div><b>HWID reset</b><span>Self-service in your panel</span></div><Icon name="arrow" /></Link>
                  </div>
                </div>
              )}
            </div>
            <Faq />
          </div>
        </div>
      </section>
    </PublicLayout>
  );
}
