import { useCallback, useEffect, useState, type ReactNode } from 'react';
import {
  NavLink,
  Navigate,
  Outlet,
  Link,
  useLocation,
  useNavigate,
} from 'react-router-dom';
import {
  ArrowUpRight,
  BookOpen,
  Briefcase,
  FileText,
  FolderOpen,
  Gauge,
  HardDrive,
  Keyboard,
  HelpCircle,
  FilePenLine,
  Trash2,
  Languages,
  Layers,
  LayoutGrid,
  LogOut,
  Menu,
  Moon,
  Settings,
  Shield,
  ShieldCheck,
  Search,
  Sun,
  Upload,
  Users,
  Workflow,
  X,
} from 'lucide-react';
import { useAuth } from '@/lib/auth';
import { useI18n } from '@/lib/i18n';
import { useTheme, type Theme } from '@/lib/theme';
import { cn, formatBytes, initials, safeStorageGet, safeStorageSet } from '@/lib/utils';
import { useJobWatcher } from '@/lib/job-watcher';
import { ShortcutsDialog, useWorkspaceShortcuts } from '@/components/shortcuts';
import { Badge, Button, ButtonLink, Menu as PopMenu, MenuItem } from '@/components/ui';
import { CommandPalette } from '@/components/command-palette';
import { localizedPublicPath, publicRoute } from '@/lib/publicRoutes';

export function Logo({ compact = false }: { compact?: boolean }) {
  const { language, t } = useI18n();
  return (
    <Link
      to={localizedPublicPath('/', language)}
      className="inline-flex items-center gap-2.5 rounded-lg focus-visible:outline focus-visible:outline-2 focus-visible:outline-offset-4 focus-visible:outline-accent"
      aria-label="DocForge"
    >
      <span className="relative flex size-9 items-center justify-center rounded-xl bg-accent text-accent-contrast shadow-sm">
        <svg viewBox="0 0 64 64" className="size-6" aria-hidden="true">
          <path
            d="M18 10h20l10 10v30a4 4 0 0 1-4 4H18a4 4 0 0 1-4-4V14a4 4 0 0 1 4-4z"
            fill="currentColor"
            opacity="0.18"
          />
          <path
            d="M18 10h20l10 10v30a4 4 0 0 1-4 4H18a4 4 0 0 1-4-4V14a4 4 0 0 1 4-4z"
            fill="none"
            stroke="currentColor"
            strokeWidth="3.5"
          />
          <path d="M38 10v10h10" fill="none" stroke="currentColor" strokeWidth="3.5" />
          <path
            d="M22 30h18M22 37h18M22 23h9"
            stroke="currentColor"
            strokeWidth="3.5"
            strokeLinecap="round"
          />
        </svg>
      </span>
      {!compact && (
        <span className="flex flex-col leading-none">
          <span className="font-serif text-lg font-bold tracking-tight">DocForge</span>
          <span className="mt-1 text-[10px] font-medium uppercase tracking-[0.18em] text-muted">
            {t('nav.workspace')}
          </span>
        </span>
      )}
    </Link>
  );
}

function ThemeMenu() {
  const { theme, setTheme } = useTheme();
  const { t } = useI18n();
  const [mounted, setMounted] = useState(false);
  useEffect(() => setMounted(true), []);
  if (!mounted) return null;
  const options: Array<{ value: Theme; label: string; icon: typeof Sun }> = [
    { value: 'light', label: t('settings.themeLight'), icon: Sun },
    { value: 'dark', label: t('settings.themeDark'), icon: Moon },
    { value: 'system', label: t('settings.themeSystem'), icon: Gauge },
  ];
  const current = options.find((option) => option.value === theme) ?? options[2];
  return (
    <PopMenu
      trigger={
        <Button variant="ghost" size="icon" aria-label={t('settings.theme')}>
          <current.icon className="size-4" />
        </Button>
      }
    >
      {(close) =>
        options.map((option) => (
          <MenuItem
            key={option.value}
            icon={<option.icon className="size-4" />}
            onClick={() => {
              setTheme(option.value);
              close();
            }}
          >
            {option.label}
          </MenuItem>
        ))
      }
    </PopMenu>
  );
}

function LanguageToggle() {
  const { language, setLanguage, t } = useI18n();
  const location = useLocation();
  const navigate = useNavigate();
  const toggle = () => {
    const next = language === 'en' ? 'ro' : 'en';
    const route = publicRoute(location.pathname);
    setLanguage(next);
    if (route) {
      void navigate({
        pathname: localizedPublicPath(route.englishPath, next),
        search: location.search,
        hash: location.hash,
      });
    }
  };
  return (
    <Button
      variant="ghost"
      size="sm"
      onClick={toggle}
      aria-label={t('nav.language')}
      className="font-mono text-xs uppercase"
    >
      <Languages className="size-4" />
      {language}
    </Button>
  );
}

export function PublicHeader() {
  const { t, language } = useI18n();
  const toolsPath = localizedPublicPath('/tools', language);
  const privacyPath = localizedPublicPath('/privacy', language);
  const helpPath = localizedPublicPath('/help', language);
  const { user } = useAuth();
  const [open, setOpen] = useState(false);
  const location = useLocation();
  useEffect(() => {
    setOpen(false);
  }, [location.pathname]);
  return (
    <header className="sticky top-0 z-30 border-b border-line/70 bg-canvas/88 backdrop-blur-md">
      <div className="mx-auto flex h-16 max-w-6xl items-center justify-between gap-4 px-4 sm:px-6">
        <Logo />
        <nav className="hidden items-center gap-1 md:flex" aria-label="Main">
          <NavLink
            to={toolsPath}
            className={({ isActive }) =>
              cn(
                'rounded-lg px-3 py-2 text-sm font-medium text-muted hover:bg-surface-2 hover:text-ink',
                isActive && 'text-ink',
              )
            }
          >
            {t('nav.tools')}
          </NavLink>
          <a
            href={`${localizedPublicPath('/', language)}#features`}
            className="rounded-lg px-3 py-2 text-sm font-medium text-muted hover:bg-surface-2 hover:text-ink"
          >
            {t('nav.features')}
          </a>
          <Link
            to={privacyPath}
            className="rounded-lg px-3 py-2 text-sm font-medium text-muted hover:bg-surface-2 hover:text-ink"
          >
            {t('nav.privacy')}
          </Link>
          <Link
            to={helpPath}
            className="rounded-lg px-3 py-2 text-sm font-medium text-muted hover:bg-surface-2 hover:text-ink"
          >
            {t('nav.help')}
          </Link>
        </nav>
        <div className="flex items-center gap-1">
          <LanguageToggle />
          <ThemeMenu />
          {user ? (
            <ButtonLink to="/app" size="sm" className="gap-1.5">
              {t('nav.openApp')}
              <ArrowUpRight className="size-3.5" />
            </ButtonLink>
          ) : (
            <div className="hidden items-center gap-2 sm:flex">
              <ButtonLink variant="ghost" size="sm" to="/login">
                {t('nav.login')}
              </ButtonLink>
              <ButtonLink size="sm" to="/register">
                {t('nav.register')}
              </ButtonLink>
            </div>
          )}
          <Button
            variant="ghost"
            size="icon"
            className="md:hidden"
            onClick={() => setOpen((value) => !value)}
            aria-label={t('nav.menu')}
            aria-expanded={open}
          >
            {open ? <X className="size-5" /> : <Menu className="size-5" />}
          </Button>
        </div>
      </div>
      {open && (
        <div className="border-t border-line bg-canvas px-4 py-3 md:hidden">
          <nav className="flex flex-col gap-1" aria-label="Mobile">
            <Link to={toolsPath} className="rounded-lg px-3 py-2 text-sm hover:bg-surface-2">
              {t('nav.tools')}
            </Link>
            <Link to={privacyPath} className="rounded-lg px-3 py-2 text-sm hover:bg-surface-2">
              {t('nav.privacy')}
            </Link>
            <Link to={helpPath} className="rounded-lg px-3 py-2 text-sm hover:bg-surface-2">
              {t('nav.help')}
            </Link>
            <div className="mt-2 flex gap-2 border-t border-line pt-3">
              {user ? (
                <ButtonLink size="sm" className="flex-1" to="/app">
                  {t('nav.openApp')}
                </ButtonLink>
              ) : (
                <>
                  <ButtonLink variant="outline" size="sm" className="flex-1" to="/login">
                    {t('nav.login')}
                  </ButtonLink>
                  <ButtonLink size="sm" className="flex-1" to="/register">
                    {t('nav.register')}
                  </ButtonLink>
                </>
              )}
            </div>
          </nav>
        </div>
      )}
    </header>
  );
}

export function PublicFooter() {
  const { t, language } = useI18n();
  return (
    <footer className="border-t border-line bg-surface/60">
      <div className="mx-auto grid max-w-6xl gap-10 px-4 py-12 sm:px-6 md:grid-cols-[1.4fr_1fr_1fr_1fr]">
        <div>
          <Logo />
          <p className="mt-4 max-w-xs text-sm leading-relaxed text-muted">
            {t('landing.footerTagline')}
          </p>
          <p className="mt-4 inline-flex items-center gap-1.5 text-xs text-muted">
            <ShieldCheck className="size-3.5 text-accent" />
            {t('landing.openSource')}
          </p>
        </div>
        <div>
          <p className="text-xs font-semibold uppercase tracking-wider text-muted">
            {t('footer.product')}
          </p>
          <ul className="mt-3 space-y-2 text-sm">
            <li><Link className="text-muted hover:text-ink" to={localizedPublicPath('/tools', language)}>{t('footer.tools')}</Link></li>
            <li><Link className="text-muted hover:text-ink" to="/login">{t('footer.login')}</Link></li>
            <li><Link className="text-muted hover:text-ink" to="/register">{t('nav.register')}</Link></li>
          </ul>
        </div>
        <div>
          <p className="text-xs font-semibold uppercase tracking-wider text-muted">
            {t('footer.resources')}
          </p>
          <ul className="mt-3 space-y-2 text-sm">
            <li><Link className="text-muted hover:text-ink" to={localizedPublicPath('/help', language)}>{t('footer.help')}</Link></li>
            <li><a className="text-muted hover:text-ink" href="/api/v1/openapi.yaml">{t('footer.api')}</a></li>
            <li><a className="text-muted hover:text-ink" href="/health">{t('landing.footerStatus')}</a></li>
          </ul>
        </div>
        <div>
          <p className="text-xs font-semibold uppercase tracking-wider text-muted">
            {t('footer.legal')}
          </p>
          <ul className="mt-3 space-y-2 text-sm">
            <li><Link className="text-muted hover:text-ink" to={localizedPublicPath('/privacy', language)}>{t('footer.privacy')}</Link></li>
            <li><Link className="text-muted hover:text-ink" to={`${localizedPublicPath('/help', language)}#limits`}>{t('landing.footerLimits')}</Link></li>
          </ul>
        </div>
      </div>
      <div className="border-t border-line px-4 py-4 text-center text-xs text-muted">
        © {new Date().getFullYear()} {t('footer.copyright')}
      </div>
    </footer>
  );
}

export function PublicLayout() {
  const { t } = useI18n();
  return (
    <div className="flex min-h-screen flex-col">
      <a
        href="#main"
        className="sr-only focus:not-sr-only focus:fixed focus:left-4 focus:top-4 focus:z-50 focus:rounded-lg focus:bg-accent focus:px-4 focus:py-2 focus:text-accent-contrast"
      >
        {t('common.skipToContent')}
      </a>
      <PublicHeader />
      <main id="main" className="flex-1">
        <Outlet />
      </main>
      <PublicFooter />
    </div>
  );
}

const navItems = [
  { to: '/app', end: true, key: 'nav.dashboard', icon: LayoutGrid },
  { to: '/app/library', key: 'nav.library', icon: FolderOpen },
  { to: '/app/drafts', key: 'nav.drafts', icon: FilePenLine },
  { to: '/app/trash', key: 'nav.trash', icon: Trash2 },
  { to: '/app/workflows', key: 'nav.workflows', icon: Workflow },
  { to: '/app/batch', key: 'nav.batch', icon: Layers },
  { to: '/app/tools', key: 'nav.tools', icon: Briefcase },
  { to: '/app/jobs', key: 'nav.jobs', icon: Gauge },
  { to: '/app/settings', key: 'nav.settings', icon: Settings },
  { to: '/app/security', key: 'nav.security', icon: Shield },
] as const;

// Full-screen document views keep their own toolbars at the bottom.
function hidesBottomNav(pathname: string): boolean {
  return /^\/app\/(documents\/[^/]+|organize\/|compare\/)/.test(pathname);
}

function MobileNav() {
  const { t } = useI18n();
  const item = (to: string, label: string, Icon: typeof LayoutGrid, end = false) => (
    <NavLink
      to={to}
      end={end}
      className={({ isActive }) =>
        cn(
          'flex min-w-0 flex-1 flex-col items-center gap-0.5 rounded-lg py-1.5 text-[10px] font-medium',
          isActive ? 'text-accent' : 'text-muted',
        )
      }
    >
      <Icon className="size-5" />
      <span className="max-w-full truncate">{label}</span>
    </NavLink>
  );
  return (
    <nav
      aria-label={t('nav.mobile')}
      className="fixed inset-x-0 bottom-0 z-30 border-t border-line bg-surface/95 px-2 pb-[max(0.25rem,env(safe-area-inset-bottom))] pt-1 backdrop-blur lg:hidden"
    >
      <div className="mx-auto flex max-w-md items-end gap-1">
        {item('/app', t('nav.dashboard'), LayoutGrid, true)}
        {item('/app/library', t('nav.library'), FolderOpen)}
        <Link
          to="/app/library?upload=1"
          aria-label={t('library.upload')}
          className="-mt-5 flex size-12 shrink-0 items-center justify-center rounded-2xl bg-accent text-accent-contrast shadow-lg shadow-accent/30 transition-transform active:scale-95"
        >
          <Upload className="size-5" />
        </Link>
        {item('/app/tools', t('nav.tools'), Briefcase)}
        {item('/app/jobs', t('nav.jobs'), Gauge)}
      </div>
    </nav>
  );
}

export function AppShell() {
  const { t, language } = useI18n();
  const { user, logout, storageUsed } = useAuth();
  const location = useLocation();
  const navigate = useNavigate();
  const [drawer, setDrawer] = useState(false);
  const [commandOpen, setCommandOpen] = useState(false);
  const [shortcutsOpen, setShortcutsOpen] = useState(false);
  const [quotaDismissed, setQuotaDismissed] = useState(
    () => safeStorageGet('session', 'docforge.quotaDismissed') === '1',
  );
  useJobWatcher();
  useWorkspaceShortcuts({
    onHelp: useCallback(() => setShortcutsOpen(true), []),
    onSearch: useCallback(() => setCommandOpen(true), []),
  });

  useEffect(() => {
    setDrawer(false);
  }, [location.pathname]);

  useEffect(() => {
    if (!drawer) return;
    const prevOverflow = document.body.style.overflow;
    document.body.style.overflow = 'hidden';
    const onKey = (event: KeyboardEvent) => {
      if (event.key === 'Escape') setDrawer(false);
    };
    window.addEventListener('keydown', onKey);
    return () => {
      document.body.style.overflow = prevOverflow;
      window.removeEventListener('keydown', onKey);
    };
  }, [drawer]);

  useEffect(() => {
    const listener = (event: KeyboardEvent) => {
      if ((event.ctrlKey || event.metaKey) && event.key.toLowerCase() === 'k') {
        event.preventDefault();
        setCommandOpen((value) => !value);
      }
    };
    window.addEventListener('keydown', listener);
    return () => window.removeEventListener('keydown', listener);
  }, []);

  if (!user) return null;
  const quota = user.storage_quota_bytes || 1;
  const usedPercent = Math.min(100, (storageUsed / quota) * 100);

  const sidebar = (
    <div className="flex h-full flex-col">
      <div className="flex h-16 items-center justify-between border-b border-line px-4">
        <Logo />
        <Button
          variant="ghost"
          size="icon"
          className="lg:hidden"
          onClick={() => setDrawer(false)}
          aria-label={t('nav.closeMenu')}
        >
          <X className="size-5" />
        </Button>
      </div>
      <div className="px-3 py-4">
        <ButtonLink to="/app/library?upload=1" className="w-full justify-start gap-2">
          <Upload className="size-4" />
          {t('library.upload')}
        </ButtonLink>
      </div>
      <nav className="flex-1 space-y-1 overflow-y-auto px-3" aria-label="Workspace">
        {navItems.map((item) => (
          <NavLink
            key={item.to}
            to={item.to}
            end={'end' in item ? item.end : false}
            className={({ isActive }) =>
              cn(
                'flex items-center gap-3 rounded-lg px-3 py-2 text-sm font-medium text-muted transition-colors hover:bg-surface-2 hover:text-ink',
                isActive && 'bg-surface-2 text-ink',
              )
            }
          >
            <item.icon className="size-4" />
            {t(item.key)}
          </NavLink>
        ))}
        {user.role === 'admin' && (
          <>
            <div className="my-2 border-t border-line" />
            <NavLink
              to="/app/admin"
              className={({ isActive }) =>
                cn(
                  'flex items-center gap-3 rounded-lg px-3 py-2 text-sm font-medium text-muted transition-colors hover:bg-surface-2 hover:text-ink',
                  isActive && 'bg-surface-2 text-ink',
                )
              }
            >
              <Users className="size-4" />
              {t('nav.admin')}
              <Badge tone="info" className="ml-auto">
                admin
              </Badge>
            </NavLink>
          </>
        )}
        <div className="my-2 border-t border-line" />
        <NavLink
          to={localizedPublicPath('/help', language)}
          className="flex items-center gap-3 rounded-lg px-3 py-2 text-sm font-medium text-muted hover:bg-surface-2 hover:text-ink"
        >
          <HelpCircle className="size-4" />
          {t('nav.help')}
        </NavLink>
      </nav>
      <div className="border-t border-line p-4">
        <div className="rounded-lg bg-surface-2/70 p-3">
          <div className="flex items-center justify-between text-xs">
            <span className="font-medium text-ink">{t('library.storage')}</span>
            <span className="text-muted">{Math.round(usedPercent)}%</span>
          </div>
          <div className="mt-2 h-1.5 overflow-hidden rounded-full bg-line">
            <div
              className={cn(
                'h-full rounded-full transition-[width]',
                usedPercent > 90 ? 'bg-danger' : 'bg-accent',
              )}
              style={{ width: `${usedPercent}%` }}
            />
          </div>
          <p className="mt-2 text-[11px] text-muted">
            {formatBytes(storageUsed, language)} / {formatBytes(quota, language)}
          </p>
        </div>
      </div>
    </div>
  );

  return (
    <div className="min-h-screen bg-canvas">
      <a
        href="#main"
        className="sr-only focus:not-sr-only focus:fixed focus:left-4 focus:top-4 focus:z-50 focus:rounded-lg focus:bg-accent focus:px-4 focus:py-2 focus:text-accent-contrast"
      >
        {t('common.skipToContent')}
      </a>
      <aside className="fixed inset-y-0 left-0 z-30 hidden w-64 border-r border-line bg-surface lg:block">
        {sidebar}
      </aside>
      {drawer && (
        <div
          className="fixed inset-0 z-40 lg:hidden"
          role="dialog"
          aria-modal="true"
          aria-label={t('nav.menu')}
        >
          <button
            type="button"
            className="absolute inset-0 bg-black/40"
            onClick={() => setDrawer(false)}
            aria-label={t('nav.closeMenu')}
          />
          <aside className="relative h-full w-72 max-w-[85vw] border-r border-line bg-surface">
            {sidebar}
          </aside>
        </div>
      )}
      <CommandPalette open={commandOpen} onClose={() => setCommandOpen(false)} />
      <ShortcutsDialog open={shortcutsOpen} onClose={() => setShortcutsOpen(false)} />
      <div className="lg:pl-64">
        <header className="sticky top-0 z-20 flex h-14 items-center justify-between gap-3 border-b border-line/80 bg-canvas/90 px-4 backdrop-blur sm:px-6">
          <div className="flex items-center gap-2">
            <Button
              variant="ghost"
              size="icon"
              className="lg:hidden"
              onClick={() => setDrawer(true)}
              aria-label={t('nav.menu')}
            >
              <Menu className="size-5" />
            </Button>
            <Link
              to="/app/library"
              className="hidden items-center gap-1.5 text-sm font-medium text-muted hover:text-ink sm:flex"
            >
              <FileText className="size-4" />
              {t('nav.library')}
            </Link>
          </div>
          <div className="flex items-center gap-1">
            <Button
              variant="ghost"
              size="sm"
              className="gap-2 text-muted"
              onClick={() => setCommandOpen(true)}
              aria-label={t('palette.open')}
            >
              <Search className="size-4" />
              <span className="hidden text-xs md:inline">{t('palette.title')}</span>
              <kbd className="hidden rounded border border-line px-1 py-0.5 font-sans text-[9px] pointer-fine:md:inline">
                {/Mac|iPhone|iPad/i.test(navigator.platform || navigator.userAgent) ? '⌘ K' : 'Ctrl K'}
              </kbd>
            </Button>
            <LanguageToggle />
            <ThemeMenu />
            <PopMenu
              trigger={
                <Button variant="ghost" size="sm" className="gap-2 pl-1.5">
                  <span className="flex size-7 items-center justify-center rounded-full bg-surface-2 text-xs font-semibold">
                    {initials(user.display_name || user.email)}
                  </span>
                  <span className="hidden max-w-32 truncate text-xs sm:inline">
                    {user.display_name || user.email}
                  </span>
                </Button>
              }
            >
              {(close) => (
                <>
                  <div className="px-3 py-2">
                    <p className="truncate text-sm font-medium">{user.display_name || user.email}</p>
                    <p className="truncate text-xs text-muted">{user.email}</p>
                  </div>
                  <div className="my-1 border-t border-line" />
                  <MenuItem icon={<BookOpen className="size-4" />} onClick={() => { close(); navigate('/app/settings'); }}>
                    {t('nav.settings')}
                  </MenuItem>
                  <MenuItem icon={<Shield className="size-4" />} onClick={() => { close(); navigate('/app/security'); }}>
                    {t('nav.security')}
                  </MenuItem>
                  <MenuItem
                    icon={<Keyboard className="size-4" />}
                    onClick={() => {
                      close();
                      setShortcutsOpen(true);
                    }}
                  >
                    {t('shortcuts.title')}
                  </MenuItem>
                  <MenuItem icon={<LogOut className="size-4" />} danger onClick={() => { close(); void logout(); }}>
                    {t('nav.logout')}
                  </MenuItem>
                </>
              )}
            </PopMenu>
          </div>
        </header>
        <main
          id="main"
          className={cn(
            'mx-auto max-w-7xl px-4 py-6 sm:px-6 lg:py-8',
            !hidesBottomNav(location.pathname) && 'pb-28 lg:pb-8',
          )}
        >
          {usedPercent >= 90 && !quotaDismissed && (
            <div
              role="status"
              className="mb-5 flex flex-wrap items-center gap-x-3 gap-y-2 rounded-xl border border-warn/40 bg-warn/10 px-4 py-3 text-sm"
            >
              <HardDrive className="size-4 shrink-0 text-warn" />
              <p className="min-w-0 flex-1">
                <span className="font-semibold">{t('quota.title', { percent: Math.round(usedPercent) })}</span>{' '}
                <span className="text-muted">{t('quota.body')}</span>
              </p>
              <div className="flex items-center gap-2">
                <ButtonLink to="/app/trash" size="sm" variant="outline">
                  {t('nav.trash')}
                </ButtonLink>
                <Button
                  variant="ghost"
                  size="icon"
                  aria-label={t('common.dismiss')}
                  onClick={() => {
                    safeStorageSet('session', 'docforge.quotaDismissed', '1');
                    setQuotaDismissed(true);
                  }}
                >
                  <X className="size-4" />
                </Button>
              </div>
            </div>
          )}
          <Outlet />
        </main>
      </div>
      {!hidesBottomNav(location.pathname) && <MobileNav />}
    </div>
  );
}

export function ProtectedRoute() {
  const { user, loading } = useAuth();
  const { workspaceReady } = useI18n();
  const location = useLocation();
  if (loading || (user && !workspaceReady)) {
    return (
      <div className="flex min-h-screen items-center justify-center bg-canvas">
        <div className="flex items-center gap-3 text-sm text-muted">
          <span className="size-4 animate-spin rounded-full border-2 border-line border-t-accent" />
          Loading…
        </div>
      </div>
    );
  }
  if (!user) {
    const next = `${location.pathname}${location.search}${location.hash}`;
    return <Navigate to={`/login?next=${encodeURIComponent(next)}`} replace />;
  }
  return <Outlet />;
}

export function AdminRoute() {
  const { user } = useAuth();
  if (!user) return <Navigate to="/login" replace />;
  if (user.role !== 'admin') return <Navigate to="/app" replace />;
  return <Outlet />;
}

export function PageHeader({
  title,
  description,
  actions,
  eyebrow,
}: {
  title: string;
  description?: string;
  actions?: ReactNode;
  eyebrow?: string;
}) {
  return (
    <div className="mb-6 flex flex-wrap items-end justify-between gap-4">
      <div>
        {eyebrow && (
          <p className="mb-1 text-xs font-semibold uppercase tracking-[0.16em] text-accent">
            {eyebrow}
          </p>
        )}
        <h1 className="font-serif text-2xl font-semibold tracking-tight sm:text-3xl">
          {title}
        </h1>
        {description && (
          <p className="mt-1.5 max-w-2xl text-sm leading-relaxed text-muted">
            {description}
          </p>
        )}
      </div>
      {actions && <div className="flex flex-wrap items-center gap-2">{actions}</div>}
    </div>
  );
}
