import { createContext, useCallback, useContext, useEffect, useRef, useState } from 'react';
import { Link } from 'react-router-dom';
import Icon from '../lib/Icon.jsx';
import { SITE } from '../config.js';

/* ---------------- helpers ---------------- */
export const fmtDate = (ts) => (ts ? new Date(ts).toLocaleDateString(undefined, { year: 'numeric', month: 'short', day: '2-digit' }) : '—');
export const fmtDateTime = (ts) => (ts ? new Date(ts).toLocaleString(undefined, { year: 'numeric', month: 'short', day: '2-digit', hour: '2-digit', minute: '2-digit' }) : '—');

export function Logo({ to = '/' }) {
  return (
    <Link to={to} className="logo" aria-label={`${SITE.brand.name} home`}>
      <img className="mark" src="/logo-mark.svg" alt="" />
      <span>{SITE.brand.logoA}<b>{SITE.brand.logoB}</b></span>
    </Link>
  );
}

export const Badge = ({ color = 'gray', children }) => <span className={`badge ${color}`}>{children}</span>;

/** Button that shows a spinner while `loading` is true */
export function Btn({ loading, children, className = '', ...rest }) {
  return (
    <button className={`btn ${className}`} disabled={loading || rest.disabled} {...rest}>
      {loading ? <span className="spinner" /> : children}
    </button>
  );
}

/* ---------------- Toasts ---------------- */
const ToastCtx = createContext(() => {});
export const useToast = () => useContext(ToastCtx);

export function ToastProvider({ children }) {
  const [items, setItems] = useState([]);
  const push = useCallback((type, title, msg = '', ms = 4200) => {
    const id = Math.random().toString(36).slice(2);
    setItems((l) => [...l, { id, type, title, msg }]);
    setTimeout(() => setItems((l) => l.map((t) => (t.id === id ? { ...t, out: true } : t))), ms);
    setTimeout(() => setItems((l) => l.filter((t) => t.id !== id)), ms + 350);
  }, []);
  const ic = { success: 'checkCircle', error: 'xCircle', info: 'info' };
  return (
    <ToastCtx.Provider value={push}>
      {children}
      <div className="toasts">
        {items.map((t) => (
          <div key={t.id} className={`toast ${t.type} ${t.out ? 'out' : ''}`}>
            <Icon name={ic[t.type] || 'info'} />
            <div><b>{t.title}</b>{t.msg && <span>{t.msg}</span>}</div>
          </div>
        ))}
      </div>
    </ToastCtx.Provider>
  );
}

export function useCopy() {
  const toast = useToast();
  return async (text) => {
    try { await navigator.clipboard.writeText(text); }
    catch { const ta = document.createElement('textarea'); ta.value = text; document.body.appendChild(ta); ta.select(); document.execCommand('copy'); ta.remove(); }
    toast('success', 'Copied to clipboard', text.length > 48 ? '' : text, 2200);
  };
}

/* ---------------- Modal (promise based) ----------------
   const ok = await modal({ title, text, confirm, danger, field: { label, placeholder } })
   → false when cancelled, true (or the field value as string) when confirmed           */
const ModalCtx = createContext(async () => false);
export const useModal = () => useContext(ModalCtx);

export function ModalProvider({ children }) {
  const [m, setM] = useState(null);
  const [open, setOpen] = useState(false);
  const [val, setVal] = useState('');
  const resolver = useRef(null);
  const modal = useCallback((opts) => new Promise((res) => {
    resolver.current = res; setVal(''); setM(opts); requestAnimationFrame(() => setOpen(true));
  }), []);
  const close = (result) => { setOpen(false); setTimeout(() => setM(null), 250); resolver.current && resolver.current(result); };
  return (
    <ModalCtx.Provider value={modal}>
      {children}
      {m && (
        <div className={`modal-backdrop ${open ? 'open' : ''}`} onMouseDown={(e) => e.target === e.currentTarget && close(false)}>
          <div className="modal" role="dialog" aria-modal="true">
            <h3>{m.title}</h3>
            {m.text && <p>{m.text}</p>}
            {m.field && (
              <div className="field"><label>{m.field.label}</label>
                <input className="input" autoFocus value={val} placeholder={m.field.placeholder} onChange={(e) => setVal(e.target.value)} />
              </div>
            )}
            <div className="modal-actions">
              <button className="btn btn-subtle" onClick={() => close(false)}>{m.cancel || 'Cancel'}</button>
              <button className={`btn ${m.danger ? 'btn-danger' : 'btn-primary'}`} onClick={() => close(m.field ? val : true)}>{m.confirm || 'Confirm'}</button>
            </div>
          </div>
        </div>
      )}
    </ModalCtx.Provider>
  );
}

/* ---------------- Scroll reveal + card spotlight ---------------- */
export function useReveal(deps = []) {
  useEffect(() => {
    const els = document.querySelectorAll('.reveal:not(.in)');
    if (!('IntersectionObserver' in window)) { els.forEach((e) => e.classList.add('in')); return; }
    const io = new IntersectionObserver((entries) => entries.forEach((e) => { if (e.isIntersecting) { e.target.classList.add('in'); io.unobserve(e.target); } }), { threshold: 0.12, rootMargin: '0px 0px -40px 0px' });
    els.forEach((e) => io.observe(e));
    return () => io.disconnect();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, deps);
}

export function useSpotlight() {
  useEffect(() => {
    const onMove = (e) => {
      const card = e.target.closest && e.target.closest('.card.spot');
      if (!card) return;
      const r = card.getBoundingClientRect();
      card.style.setProperty('--mx', `${e.clientX - r.left}px`);
      card.style.setProperty('--my', `${e.clientY - r.top}px`);
    };
    document.addEventListener('pointermove', onMove, { passive: true });
    return () => document.removeEventListener('pointermove', onMove);
  }, []);
}
