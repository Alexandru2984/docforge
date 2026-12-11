import { useEffect, useMemo, useState } from 'react';
import { Link, useLocation } from 'react-router-dom';
import { ArrowRight, Search } from 'lucide-react';
import { api } from '@/lib/api';
import { useAsync, usePageMeta } from '@/lib/hooks';
import { useI18n } from '@/lib/i18n';
import { useAuth } from '@/lib/auth';
import type { Capabilities } from '@/lib/types';
import { toolCategories, tools, type ToolCategory } from '@/lib/tools';
import { absoluteUrl, toolPath, toolSeoByKind } from '@/lib/seo';
import { Badge, Input } from '@/components/ui';
import { cn } from '@/lib/utils';

export function ToolsPage() {
  const { t, setLanguage } = useI18n();
  const { pathname } = useLocation();
  const language = pathname.startsWith('/ro/') ? 'ro' : 'en';
  const { user } = useAuth();
  const [query, setQuery] = useState('');
  const [category, setCategory] = useState<ToolCategory | 'all'>('all');
  const { data: capabilities } = useAsync(
    () => api<Capabilities>('/capabilities'),
    [],
  );
  useEffect(() => {
    if (language === 'ro') setLanguage('ro');
  }, [language, setLanguage]);
  usePageMeta({
    title:
      language === 'ro'
        ? 'Unelte pentru documente — DocForge'
        : 'Document tools — DocForge',
    description:
      language === 'ro'
        ? 'Combină, separă, comprimă, OCR, convertește, redactează, protejează și compară PDF-uri pe un server privat.'
        : 'Merge, split, compress, OCR, convert, redact, protect and compare PDFs and office documents on a private server.',
    canonical: absoluteUrl(language === 'ro' ? '/ro/tools' : '/tools'),
  });

  const filtered = useMemo(() => {
    const needle = query.trim().toLowerCase();
    return tools.filter((tool) => {
      if (!toolSeoByKind.has(tool.kind)) return false;
      if (category !== 'all' && tool.category !== category) return false;
      if (!needle) return true;
      return (
        t(tool.titleKey).toLowerCase().includes(needle) ||
        t(tool.descriptionKey).toLowerCase().includes(needle) ||
        tool.kind.includes(needle)
      );
    });
  }, [query, category, t]);

  const available = (tool: (typeof tools)[number]) => {
    if (!capabilities) return true;
    if (tool.feature && capabilities.features?.[tool.feature] === false)
      return false;
    if (tool.kind === 'ocr' && !capabilities.tools?.tesseract) return false;
    if (tool.kind === 'office_to_pdf' && !capabilities.tools?.libreoffice)
      return false;
    return true;
  };

  return (
    <div className="mx-auto max-w-6xl px-4 py-12 sm:px-6 lg:py-16">
      <div className="max-w-2xl">
        <p className="text-xs font-semibold uppercase tracking-[0.18em] text-accent">
          DocForge
        </p>
        <h1 className="mt-2 font-serif text-4xl font-semibold tracking-tight">
          {t('tools.title')}
        </h1>
        <p className="mt-3 text-sm leading-relaxed text-muted">{t('tools.subtitle')}</p>
      </div>

      <div className="mt-8 flex flex-col gap-3 lg:flex-row lg:items-center lg:justify-between">
        <div className="relative max-w-sm flex-1">
          <Search className="pointer-events-none absolute left-3 top-1/2 size-4 -translate-y-1/2 text-muted" />
          <Input
            value={query}
            onChange={(event) => setQuery(event.target.value)}
            placeholder={t('tools.searchPlaceholder')}
            className="pl-9"
            aria-label={t('tools.searchPlaceholder')}
          />
        </div>
        <div className="flex flex-wrap gap-1.5">
          <button
            type="button"
            onClick={() => setCategory('all')}
            className={cn(
              'rounded-full border px-3 py-1.5 text-xs font-medium transition-colors',
              category === 'all'
                ? 'border-accent bg-accent text-accent-contrast'
                : 'border-line bg-surface text-muted hover:text-ink',
            )}
          >
            {t('common.all')}
          </button>
          {toolCategories.map((item) => (
            <button
              key={item.value}
              type="button"
              onClick={() => setCategory(item.value)}
              className={cn(
                'rounded-full border px-3 py-1.5 text-xs font-medium transition-colors',
                category === item.value
                  ? 'border-accent bg-accent text-accent-contrast'
                  : 'border-line bg-surface text-muted hover:text-ink',
              )}
            >
              {t(item.labelKey)}
            </button>
          ))}
        </div>
      </div>

      <div className="mt-8 grid gap-3 sm:grid-cols-2 lg:grid-cols-3">
        {filtered.map((tool) => {
          const seo = toolSeoByKind.get(tool.kind);
          if (!seo) return null;
          const enabled = available(tool);
          const target = enabled
            ? toolPath(seo.slug, language)
            : user
              ? `/app/tools/${tool.kind}`
              : `/login?next=${encodeURIComponent(`/app/tools/${tool.kind}`)}`;
          const content = (
            <div
              className={cn(
                'group flex h-full flex-col rounded-xl border border-line bg-surface p-5 transition-all',
                enabled
                  ? 'hover:-translate-y-0.5 hover:border-accent/40 hover:shadow-lg'
                  : 'opacity-60',
              )}
            >
              <div className="flex items-start justify-between gap-3">
                <span className="flex size-10 items-center justify-center rounded-xl bg-accent/10 text-accent">
                  <tool.icon className="size-5" />
                </span>
                {tool.destructive && <Badge tone="warning">{t('common.warning')}</Badge>}
                {!enabled && <Badge>{t('common.disabled')}</Badge>}
              </div>
              <h2 className="mt-4 text-sm font-semibold">{t(tool.titleKey)}</h2>
              <p className="mt-1.5 flex-1 text-xs leading-relaxed text-muted">
                {t(tool.descriptionKey)}
              </p>
              <span className="mt-4 inline-flex items-center gap-1 text-[11px] font-medium text-accent">
                {enabled ? t('common.open') : t('tools.notAvailable')}
                {enabled && <ArrowRight className="size-3 transition-transform group-hover:translate-x-0.5" />}
              </span>
            </div>
          );
          return enabled ? (
            <Link key={tool.kind} to={target} className="block h-full">
              {content}
            </Link>
          ) : (
            <div key={tool.kind} aria-disabled="true">
              {content}
            </div>
          );
        })}
      </div>
      {filtered.length === 0 && (
        <p className="mt-10 text-center text-sm text-muted">{t('library.noResults')}</p>
      )}

      {capabilities && (
        <div className="mt-12 flex flex-wrap items-center gap-x-6 gap-y-2 rounded-xl border border-line bg-surface px-5 py-4 text-xs text-muted">
          <span>
            {t('common.upload')}: {Math.round(capabilities.max_upload_bytes / (1024 * 1024))} MB
          </span>
          <span>
            {t('admin.maxPages')}: {capabilities.max_pages}
          </span>
          <span>
            OCR: {capabilities.ocr_languages.join(' + ') || t('common.unknown')}
          </span>
          <span>
            {t('admin.emailStatus')}:{' '}
            {capabilities.mail_configured
              ? t('admin.emailConfigured')
              : t('admin.emailNotConfigured')}
          </span>
        </div>
      )}
    </div>
  );
}
