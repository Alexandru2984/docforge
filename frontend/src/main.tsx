import { StrictMode } from 'react';
import { createRoot } from 'react-dom/client';
import { BrowserRouter } from 'react-router-dom';
import './styles.css';
import { App } from './App';
import { ThemeProvider } from '@/lib/theme';
import { I18nProvider, initialLanguage, loadLanguage } from '@/lib/i18n';
import { ToastProvider } from '@/lib/toast';
import { AuthProvider } from '@/lib/auth';

const mount = () => {
  createRoot(document.getElementById('root')!).render(
    <StrictMode>
      <BrowserRouter>
        <ThemeProvider>
          <I18nProvider>
            <ToastProvider>
              <AuthProvider>
                <App />
              </AuthProvider>
            </ToastProvider>
          </I18nProvider>
        </ThemeProvider>
      </BrowserRouter>
    </StrictMode>,
  );
};

const lang = initialLanguage();
const pathname = window.location.pathname;
const inWorkspace = pathname === '/app' || pathname.startsWith('/app/');
if (lang === 'ro' || inWorkspace) {
  void loadLanguage(lang, inWorkspace).finally(mount);
} else {
  mount();
}

if (import.meta.env.PROD && 'serviceWorker' in navigator) {
  window.addEventListener('load', () => {
    void navigator.serviceWorker.register('/sw.js', { scope: '/' }).catch(() => undefined);
  });
}
