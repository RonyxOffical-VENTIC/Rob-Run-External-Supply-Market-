import { useState } from 'react';
import { Link } from 'react-router-dom';
import Icon from '../lib/Icon.jsx';
import { Logo } from './ui.jsx';

/**
 * Sidebar + topbar layout used by the customer and admin panels.
 * nav: [{ section?: string } | { id, label, icon, count? } | { href, label, icon, external? }]
 */
export default function AppShell({ nav, view, onView, crumb, title, footer, children }) {
  const [open, setOpen] = useState(false);
  const go = (id) => { onView(id); setOpen(false); window.scrollTo({ top: 0 }); };
  return (
    <div className="app">
      <aside className={`sidebar ${open ? 'open' : ''}`}>
        <Logo />
        {nav.map((n, i) => {
          if (n.section) return <div key={i} className="side-label">{n.section}</div>;
          if (n.href) {
            return n.external
              ? <a key={i} className="side-link" href={n.href} target="_blank" rel="noopener noreferrer"><Icon name={n.icon} />{n.label}</a>
              : <Link key={i} className="side-link" to={n.href}><Icon name={n.icon} />{n.label}</Link>;
          }
          return (
            <button key={n.id} className={`side-link ${view === n.id ? 'active' : ''}`} onClick={() => go(n.id)}>
              <Icon name={n.icon} />{n.label}{n.count != null && <span className="count">{n.count}</span>}
            </button>
          );
        })}
        <div className="sidebar-foot">{footer}</div>
      </aside>
      <div className={`overlay ${open ? 'open' : ''}`} onClick={() => setOpen(false)} />
      <div className="main">
        <div className="topbar">
          <button className="icon-btn side-toggle" aria-label="Menu" onClick={() => setOpen(true)}><Icon name="menu" /></button>
          <div><div className="crumbs">{crumb}</div><h1>{title}</h1></div>
          <div className="spacer" />
          <Link to="/" className="btn btn-subtle btn-sm"><Icon name="home" /> Website</Link>
        </div>
        <div className="content view-enter" key={title}>{children}</div>
      </div>
    </div>
  );
}
