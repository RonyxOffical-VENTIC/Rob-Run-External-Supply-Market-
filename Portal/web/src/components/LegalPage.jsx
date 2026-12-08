import { useEffect, useState } from 'react';
import Icon from '../lib/Icon.jsx';
import { SITE } from '../config.js';
import { useReveal } from './ui.jsx';

/** sections: [{ title, body: JSX }] — builds numbered headings, TOC and scroll-spy */
export default function LegalPage({ title, accent, intro, notice, sections }) {
  const [active, setActive] = useState('sec-1');
  useReveal();
  useEffect(() => {
    document.title = `${title} ${accent} — ${SITE.brand.name}`;
    const io = new IntersectionObserver((es) => es.forEach((e) => e.isIntersecting && setActive(e.target.id)), { rootMargin: '-30% 0px -60% 0px' });
    document.querySelectorAll('.legal-body section[id]').forEach((s) => io.observe(s));
    return () => io.disconnect();
  }, [title, accent]);
  const jump = (e, id) => { e.preventDefault(); document.getElementById(id)?.scrollIntoView({ behavior: 'smooth' }); };
  return (
    <>
      <header className="legal-hero">
        <div className="container reveal">
          <span className="eyebrow">Legal</span>
          <h1>{title} <span className="accent">{accent}</span></h1>
          <p>Last updated: <b>[Date]</b> · {intro}</p>
        </div>
      </header>
      <main className="container legal-wrap">
        <aside className="card toc reveal">
          <h6>On this page</h6>
          <ol>{sections.map((s, i) => <li key={i}><a href={`#sec-${i + 1}`} className={active === `sec-${i + 1}` ? 'active' : ''} onClick={(e) => jump(e, `sec-${i + 1}`)}>{s.title}</a></li>)}</ol>
        </aside>
        <article className="card legal-body reveal" style={{ '--d': '.1s' }}>
          <div className="notice"><Icon name="alert" /><div><strong>Template notice:</strong> {notice}</div></div>
          {sections.map((s, i) => (
            <section key={i} id={`sec-${i + 1}`}>
              <h2><span>{String(i + 1).padStart(2, '0')}</span>{s.title}</h2>
              {s.body}
            </section>
          ))}
        </article>
      </main>
    </>
  );
}
