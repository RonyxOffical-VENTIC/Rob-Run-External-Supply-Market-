import { StrictMode, useEffect } from 'react';
import { createRoot } from 'react-dom/client';
import { BrowserRouter, Route, Routes, useLocation } from 'react-router-dom';
import './styles.css';
import { ModalProvider, ToastProvider } from './components/ui.jsx';
import { PublicLayout } from './components/Layout.jsx';
import Home from './pages/Home.jsx';
import Panel from './pages/Panel.jsx';
import Admin from './pages/Admin.jsx';
import Terms from './pages/Terms.jsx';
import Privacy from './pages/Privacy.jsx';

/** Scroll to #hash targets on public pages, otherwise to top on route change */
function ScrollManager() {
  const { pathname, hash } = useLocation();
  // Inside the panels the hash is a view switch, not a scroll target
  const target = pathname === '/panel' || pathname === '/admin' ? '' : hash;
  useEffect(() => {
    if (target) {
      const t = setTimeout(() => document.getElementById(target.slice(1))?.scrollIntoView({ behavior: 'smooth' }), 60);
      return () => clearTimeout(t);
    }
    window.scrollTo({ top: 0 });
  }, [pathname, target]);
  return null;
}

const Legal = ({ children }) => <PublicLayout><div className="page-bg" />{children}</PublicLayout>;

function App() {
  const { pathname } = useLocation();
  return (
    <>
      <ScrollManager />
      <div key={pathname} className="page-enter">
      <Routes>
        <Route path="/panel" element={<Panel />} />
        <Route path="/admin" element={<Admin />} />
        <Route path="/terms" element={<Legal><Terms /></Legal>} />
        <Route path="/privacy" element={<Legal><Privacy /></Legal>} />
        <Route path="*" element={<Home />} />
      </Routes>
      </div>
    </>
  );
}

createRoot(document.getElementById('root')).render(
  <StrictMode>
    <BrowserRouter>
      <ToastProvider>
        <ModalProvider>
          <App />
        </ModalProvider>
      </ToastProvider>
    </BrowserRouter>
  </StrictMode>
);
