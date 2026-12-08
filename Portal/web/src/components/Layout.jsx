import { useEffect, useState } from 'react';
import { Link, useLocation } from 'react-router-dom';
import Icon from '../lib/Icon.jsx';
import { SITE } from '../config.js';
import { Logo } from './ui.jsx';

const LINKS = [
  ['/#features', 'Features'],
  ['/#community', 'Community'],
  ['/#faq', 'FAQ'],
];

export function Header() {
  const [scrolled, setScrolled] = useState(false);
  const [open, setOpen] = useState(false);
  const { pathname } = useLocation();

  useEffect(() => {
    const onScroll = () => setScrolled(window.scrollY > 20);
    onScroll(); window.addEventListener('scroll', onScroll, { passive: true });
    return () => window.removeEventListener('scroll', onScroll);
  }, []);
  useEffect(() => { document.body.style.overflow = open ? 'hidden' : ''; }, [open]);
  useEffect(() => setOpen(false), [pathname]);

  const nav = LINKS.map(([href, label]) => <Link key={href} to={href} onClick={() => setOpen(false)}>{label}</Link>);
  return (
    <>
      <header className={`site-header ${scrolled ? 'scrolled' : ''}`}>
        <div className="container">
          <div className="nav-pill">
            <Logo />
            <nav className="nav" aria-label="Main">
              {nav}
              <a href={SITE.brand.discordInvite} target="_blank" rel="noopener noreferrer">Discord</a>
            </nav>
            <div className="header-actions">
              <Link to="/panel" className="btn btn-primary">Login</Link>
              <button className="icon-btn menu-toggle" aria-label="Menu" onClick={() => setOpen((o) => !o)}><Icon name={open ? 'close' : 'menu'} /></button>
            </div>
          </div>
        </div>
      </header>
      <div className={`mobile-nav ${open ? 'open' : ''}`}>
        {nav}
        <a href={SITE.brand.discordInvite} target="_blank" rel="noopener noreferrer">Discord</a>
        <Link to="/panel" className="btn btn-primary btn-lg"><Icon name="user" /> Customer Panel</Link>
      </div>
    </>
  );
}

export function Footer() {
  const b = SITE.brand;
  return (
    <footer className="site-footer">
      <div className="container">
        <div className="footer-top">
          <Logo />
          <nav className="footer-links">
            <Link to="/#features">Features</Link>
            <Link to="/#faq">FAQ</Link>
            <Link to="/panel">Customer Panel</Link>
            <a href={b.discordInvite} target="_blank" rel="noopener noreferrer">Discord</a>
          </nav>
        </div>
        <div className="footer-bottom">
          <span>© {new Date().getFullYear()} {b.name}. All rights reserved.</span>
          <span>
            <Link to="/terms">Terms of Service</Link>
            <Link to="/privacy">Privacy Policy</Link>
            <a href="#top" onClick={(e) => { e.preventDefault(); window.scrollTo({ top: 0, behavior: 'smooth' }); }}>Back to top</a>
          </span>
        </div>
      </div>
    </footer>
  );
}

/** Public page shell: header + content + footer */
export function PublicLayout({ children }) {
  return (<><Header />{children}<Footer /></>);
}
