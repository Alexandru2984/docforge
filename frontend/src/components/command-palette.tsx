import { useEffect, useMemo, useRef, useState, type ComponentType } from 'react';
import { useNavigate } from 'react-router-dom';
import {
  FilePenLine,
  FileText,
  FolderOpen,
  HelpCircle,
  Languages,
  Layers,
  LayoutGrid,
  Moon,
  Search,
  Settings,
  Shield,
  Sun,
  Trash2,
  Upload,
  Users,
  Workflow,
  Wrench,
} from 'lucide-react';
import { api } from '@/lib/api';
import { useAuth } from '@/lib/auth';
import { useI18n } from '@/lib/i18n';
import { useTheme } from '@/lib/theme';
import { localizedPublicPath } from '@/lib/publicRoutes';
import { tools } from '@/lib/tools';
import type { Doc } from '@/lib/types';
import { cn } from '@/lib/utils';

interface CommandItem {
  id: string;
  label: string;
  hint: string;
  icon: ComponentType<{ className?: string }>;
  run: () => void;
}

export function CommandPalette({
  open,
  onClose,
}: {
  open: boolean;
  onClose: () => void;
}) {
  const { t, language, setLanguage } = useI18n();
  const { user } = useAuth();
  const { resolved, setTheme } = useTheme();
  const navigate = useNavigate();
  const [query, setQuery] = useState('');
  const [active, setActive] = useState(0);
  const [documents, setDocuments] = useState<Doc[]>([]);
  const inputRef = useRef<HTMLInputElement>(null);

  useEffect(() => {
    if (!open) return;
    setQuery('');
    setActive(0);
    window.setTimeout(() => inputRef.current?.focus(), 20);
    api<{ documents: Doc[] }>('/documents?limit=30&sort=created_desc')
      .then((response) => setDocuments(response.documents))
      .catch(() => setDocuments([]));
  }, [open]);

  const items = useMemo<CommandItem[]>(() => {
    const go = (path: string) => () => {
      onClose();
      navigate(path);
    };
    const base: CommandItem[] = [
      { id: 'upload', label: t('library.upload'), hint: t('palette.navigation'), icon: Upload, run: go('/app/library?upload=1') },
      { id: 'dashboard', label: t('nav.dashboard'), hint: t('palette.navigation'), icon: LayoutGrid, run: go('/app') },
      { id: 'library', label: t('nav.library'), hint: t('palette.navigation'), icon: FolderOpen, run: go('/app/library') },
      { id: 'drafts', label: t('nav.drafts'), hint: t('palette.navigation'), icon: FilePenLine, run: go('/app/drafts') },
      { id: 'trash', label: t('nav.trash'), hint: t('palette.navigation'), icon: Trash2, run: go('/app/trash') },
      { id: 'workflows', label: t('nav.workflows'), hint: t('palette.navigation'), icon: Workflow, run: go('/app/workflows') },
      { id: 'batch', label: t('nav.batch'), hint: t('palette.navigation'), icon: Layers, run: go('/app/batch') },
      { id: 'jobs', label: t('nav.jobs'), hint: t('palette.navigation'), icon: Wrench, run: go('/app/jobs') },
      { id: 'settings', label: t('nav.settings'), hint: t('palette.navigation'), icon: Settings, run: go('/app/settings') },
      { id: 'security', label: t('nav.security'), hint: t('palette.navigation'), icon: Shield, run: go('/app/security') },
      ...(user?.role === 'admin'
        ? [{ id: 'admin', label: t('nav.admin'), hint: t('palette.navigation'), icon: Users, run: go('/app/admin') }]
        : []),
      { id: 'help', label: t('nav.help'), hint: t('palette.navigation'), icon: HelpCircle, run: go(localizedPublicPath('/help', language)) },
      {
        id: 'theme',
        label: resolved === 'dark' ? t('settings.themeLight') : t('settings.themeDark'),
        hint: t('settings.theme'),
        icon: resolved === 'dark' ? Sun : Moon,
        run: () => {
          setTheme(resolved === 'dark' ? 'light' : 'dark');
          onClose();
        },
      },
      {
        id: 'lang',
        label: language === 'en' ? 'Română' : 'English',
        hint: t('settings.language'),
        icon: Languages,
        run: () => {
          setLanguage(language === 'en' ? 'ro' : 'en');
          onClose();
        },
      },
    ];
    const toolItems = tools
      .filter((tool) => tool.kind !== 'editor_export')
      .map((tool) => ({
        id: `tool-${tool.kind}`,
        label: t(tool.titleKey),
        hint: t('palette.tool'),
        icon: tool.icon,
        run: go(`/app/tools/${tool.kind}`),
      }));
    const docItems = documents.map((doc) => ({
      id: `doc-${doc.id}`,
      label: doc.name,
      hint: t('palette.document'),
      icon: FileText,
      run: go(`/app/documents/${doc.id}`),
    }));
    return [...base, ...toolItems, ...docItems];
  }, [documents, language, navigate, onClose, resolved, setLanguage, setTheme, t, user?.role]);

  const filtered = useMemo(() => {
    const needle = query.trim().toLowerCase();
    const source = needle
      ? items.filter(
          (item) =>
            item.label.toLowerCase().includes(needle) ||
            item.hint.toLowerCase().includes(needle),
        )
      : items;
    return source.slice(0, 40);
  }, [items, query]);

  useEffect(() => {
    setActive(0);
  }, [query]);

  if (!open) return null;

  return (
    <div
      className="fixed inset-0 z-50 flex items-start justify-center bg-black/35 p-4 pt-[12vh] backdrop-blur-sm"
      role="dialog"
      aria-modal="true"
      aria-label={t('palette.title')}
      onMouseDown={(event) => {
        if (event.target === event.currentTarget) onClose();
      }}
    >
      <div className="w-full max-w-xl overflow-hidden rounded-xl border border-line bg-surface shadow-2xl">
        <div className="flex items-center gap-2 border-b border-line px-3">
          <Search className="size-4 text-muted" />
          <input
            ref={inputRef}
            value={query}
            onChange={(event) => setQuery(event.target.value)}
            onKeyDown={(event) => {
              if (event.key === 'Escape') onClose();
              else if (event.key === 'ArrowDown') {
                event.preventDefault();
                setActive((index) => Math.min(filtered.length - 1, index + 1));
              } else if (event.key === 'ArrowUp') {
                event.preventDefault();
                setActive((index) => Math.max(0, index - 1));
              } else if (event.key === 'Enter' && filtered[active]) {
                event.preventDefault();
                filtered[active].run();
              }
            }}
            placeholder={t('palette.placeholder')}
            className="h-12 w-full bg-transparent text-sm outline-none placeholder:text-muted"
            aria-label={t('palette.placeholder')}
          />
          <span className="rounded border border-line px-1.5 py-0.5 text-[10px] text-muted">Esc</span>
        </div>
        <ul className="max-h-[55vh] overflow-y-auto p-1.5" role="listbox">
          {filtered.length === 0 ? (
            <li className="px-3 py-6 text-center text-sm text-muted">
              {t('palette.noResults')}
            </li>
          ) : (
            filtered.map((item, index) => (
              <li key={item.id}>
                <button
                  type="button"
                  role="option"
                  aria-selected={index === active}
                  onMouseEnter={() => setActive(index)}
                  onClick={item.run}
                  className={cn(
                    'flex w-full items-center gap-3 rounded-lg px-3 py-2 text-left text-sm',
                    index === active ? 'bg-accent/10 text-ink' : 'text-muted hover:bg-surface-2',
                  )}
                >
                  <item.icon className="size-4 shrink-0" />
                  <span className="min-w-0 flex-1 truncate">{item.label}</span>
                  <span className="shrink-0 text-[10px] uppercase tracking-wide text-muted">
                    {item.hint}
                  </span>
                </button>
              </li>
            ))
          )}
        </ul>
        <div className="border-t border-line px-3 py-2 text-[10px] text-muted">
          {t('palette.hint')}
        </div>
      </div>
    </div>
  );
}
