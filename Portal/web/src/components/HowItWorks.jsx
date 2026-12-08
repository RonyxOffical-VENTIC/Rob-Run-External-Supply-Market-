import { useEffect, useState } from 'react';
import Icon from '../lib/Icon.jsx';
import { SITE } from '../config.js';

/* ---------- Rotating word for the hero ---------- */
const WORDS = ['licenses', 'downloads', 'HWID resets', 'Discord roles', 'support'];

export function RotatingWord() {
  // Idle until the pointer enters (or the word is tapped); then it moves to the next word
  const [i, setI] = useState(0);
  const next = () => setI((n) => (n + 1) % WORDS.length);
  const prev = (i + WORDS.length - 1) % WORDS.length;
  return (
    <span className="rot-word" onPointerEnter={(e) => e.pointerType === 'mouse' && next()} onClick={next} title="Hover to change">
      {WORDS.map((w, n) => <span key={w} aria-hidden={n !== i} className={n === i ? 'on' : n === prev ? 'out' : ''}>{w}</span>)}
    </span>
  );
}

/* ---------- How it works: numbered steps + live preview (illustrative UI) ---------- */
const STEPS = [
  ['Buy your license', `Purchase it at ${SITE.store.name}. After checkout you are sent straight here with your key.`],
  ['Create your account', 'Register in the customer panel with a username, a password and your key.'],
  ['Link Discord', 'Connect via OAuth2 and your customer role is granted instantly.'],
  ['Download & launch', 'Grab the latest loader in the panel. It checks your license and HWID on start.'],
];

function StepPreview({ step }) {
  const [copied, setCopied] = useState(false);
  useEffect(() => {
    if (!copied) return;
    const t = setTimeout(() => setCopied(false), 1400);
    return () => clearTimeout(t);
  }, [copied]);

  if (step === 0) return (
    <div className="hw-view">
      <div className="hw-ok"><span><Icon name="check" /></span><div><b>Order complete</b><small>Redirecting you to {SITE.brand.name}</small></div></div>
      <div className="hw-key">
        <small>License key</small>
        <div>
          <code className="mono">SUPPLY-••••-••••-7K2Q</code>
          <button type="button" className="hw-copy" onClick={() => setCopied(true)}><Icon name={copied ? 'check' : 'copy'} />{copied ? 'Copied' : 'Copy'}</button>
        </div>
      </div>
      <div className="hw-rows"><div><span>Duration</span><b>30 days</b></div><div><span>Status</span><b className="ok">Ready to redeem</b></div></div>
    </div>
  );
  if (step === 1) return (
    <div className="hw-view">
      <div className="hw-title">Create account</div>
      {[['Username', 'nightowl', ''], ['Password', '••••••••••', ''], ['License', 'SUPPLY-••••-7K2Q', 'mono']].map(([l, v, cls], i) => (
        <div key={l} className="hw-field" style={{ '--d': `${0.15 + i * 0.3}s` }}><small>{l}</small><div><span className={cls}>{v}</span><Icon name="check" /></div></div>
      ))}
      <div className="hw-btn">Create account</div>
    </div>
  );
  if (step === 2) return (
    <div className="hw-view">
      <div className="hw-discord"><span className="av"><Icon name="discord" /></span><div><b>nightowl</b><small>Discord account linked</small></div><em>Linked</em></div>
      <div className="hw-roles"><small>Roles</small><div><span className="role"><i />Customer</span><span className="role"><i style={{ background: '#a78bfa' }} />Updates</span></div></div>
      <div className="hw-log">
        {[['Customer role granted', '0.4s'], ['Private channels unlocked', '0.6s']].map(([t, ms], i) => (
          <div key={t} style={{ '--d': `${0.3 + i * 0.35}s` }}><span><Icon name="check" />{t}</span><em>{ms}</em></div>
        ))}
      </div>
    </div>
  );
  return (
    <div className="hw-view">
      <div className="hw-title">Loader</div>
      <div className="hw-log">
        {[['License valid', '0.1s'], ['HWID matched', '0.2s'], ['Up to date', '0.3s'], ['Ready to launch', '0.5s']].map(([t, ms], i) => (
          <div key={t} style={{ '--d': `${0.15 + i * 0.35}s` }}><span><Icon name="check" />{t}</span><em>{ms}</em></div>
        ))}
      </div>
      <div className="hw-btn go">Launch</div>
    </div>
  );
}

export function HowItWorks() {
  const [active, setActive] = useState(0);

  return (
    <section className="block" id="how">
      <div className="container">
        <div className="section-head center reveal">
          <span className="eyebrow">How it works</span>
          <h2>From key to <span className="accent">launch</span></h2>
          <p>Four steps. This is what getting started looks like.</p>
        </div>
        <div className="hw">
          <ol className="hw-steps reveal">
            {STEPS.map(([t, d], i) => (
              <li key={t}>
                <button type="button" className={`hw-step glass ${active === i ? 'on' : ''}`} onClick={() => setActive(i)} onPointerEnter={(e) => e.pointerType === 'mouse' && setActive(i)} aria-pressed={active === i}>
                  <span className="num">{String(i + 1).padStart(2, '0')}</span>
                  <div><b>{t}</b><p>{d}</p></div>
                </button>
              </li>
            ))}
          </ol>
          <div className="hw-stage reveal" style={{ '--d': '.1s' }}>
            <div className="hw-card glass" key={active}><StepPreview step={active} /></div>
          </div>
        </div>
      </div>
    </section>
  );
}
