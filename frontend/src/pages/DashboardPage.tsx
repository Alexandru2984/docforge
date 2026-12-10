import { useEffect, useState } from 'react';
import { Link } from 'react-router-dom';
import {
  ArrowRight,
  FileText,
  FolderOpen,
  Gauge,
  HardDrive,
  Plus,
  ShieldCheck,
  Upload,
} from 'lucide-react';
import { api } from '@/lib/api';
import { useAuth } from '@/lib/auth';
import { usePageMeta } from '@/lib/hooks';
import { useI18n } from '@/lib/i18n';
import type { Doc, DocumentListResponse, Job, JobListResponse } from '@/lib/types';
import { popularTools, toolByKind } from '@/lib/tools';
import { Badge, ButtonLink, Card, Progress } from '@/components/ui';
import { DocumentStatus, DocumentThumb } from '@/components/documents';
import { formatBytes, formatDate } from '@/lib/utils';

export function DashboardPage() {
  const { t, language } = useI18n();
  const { user, storageUsed, documentCount, refresh } = useAuth();
  const [documents, setDocuments] = useState<Doc[]>([]);
  const [jobs, setJobs] = useState<Job[]>([]);
  usePageMeta({ title: 'Overview — DocForge', noindex: true });

  const load = () => {
    void api<DocumentListResponse>('/documents?limit=6&sort=created_desc')
      .then((response) => setDocuments(response.documents))
      .catch(() => undefined);
    void api<JobListResponse>('/jobs?limit=5')
      .then((response) => setJobs(response.jobs))
      .catch(() => undefined);
    void refresh();
  };

  useEffect(() => {
    load();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  useEffect(() => {
    if (!jobs.some((job) => ['queued', 'running'].includes(job.status))) return;
    const timer = window.setInterval(load, 2500);
    return () => window.clearInterval(timer);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [jobs]);

  const activeJobs = jobs.filter((job) => ['queued', 'running'].includes(job.status));
  const quota = user?.storage_quota_bytes ?? 1;
  const usedPercent = Math.min(100, (storageUsed / quota) * 100);

  return (
    <div className="space-y-6">
      <div className="flex flex-wrap items-end justify-between gap-3">
        <div>
          <h1 className="font-serif text-2xl font-semibold tracking-tight sm:text-3xl">
            {t('app.welcome', {
              name: user?.display_name?.split(' ')[0] || user?.email?.split('@')[0] || '',
            })}
          </h1>
          <p className="mt-1 text-sm text-muted">{t('app.uploadHint')}</p>
        </div>
        <div className="flex gap-2">
          <ButtonLink to="/app/library?upload=1" variant="outline">
            <Upload className="size-4" />
            {t('library.upload')}
          </ButtonLink>
          <ButtonLink to="/app/library">
            <FolderOpen className="size-4" />
            {t('app.openLibrary')}
          </ButtonLink>
        </div>
      </div>

      <div className="grid gap-3 sm:grid-cols-2 lg:grid-cols-4">
        <Metric
          icon={<FileText className="size-4" />}
          label={t('app.metricsDocuments')}
          value={String(documentCount)}
          hint={t('library.allFiles')}
          href="/app/library"
        />
        <Metric
          icon={<HardDrive className="size-4" />}
          label={t('app.metricsStorage')}
          value={formatBytes(storageUsed, language)}
          hint={t('settings.usedOf', {
            used: formatBytes(storageUsed, language),
            quota: formatBytes(quota, language),
          })}
          href="/app/settings"
          progress={usedPercent}
        />
        <Metric
          icon={<Gauge className="size-4" />}
          label={t('app.metricsJobs')}
          value={String(activeJobs.length)}
          hint={t('jobs.autoRefresh')}
          href="/app/jobs"
        />
        <Metric
          icon={<ShieldCheck className="size-4" />}
          label={t('app.tipPrivacy')}
          value="100%"
          hint={t('app.tipPrivacyBody')}
        />
      </div>

      <div className="grid gap-5 lg:grid-cols-[1.25fr_0.75fr]">
        <Card className="p-4 sm:p-5">
          <div className="flex items-center justify-between gap-2">
            <h2 className="font-serif text-lg font-semibold">{t('app.quickActions')}</h2>
            <Link to="/app/tools" className="text-xs font-medium text-accent hover:underline">
              {t('landing.viewAll')}
            </Link>
          </div>
          <div className="mt-4 grid grid-cols-2 gap-2 sm:grid-cols-3">
            {popularTools.slice(0, 6).map((kind) => {
              const tool = toolByKind(kind);
              if (!tool) return null;
              return (
                <Link
                  key={kind}
                  to={`/app/tools/${kind}`}
                  className="group flex flex-col rounded-lg border border-line bg-surface-2/30 p-3 transition-colors hover:border-accent/40 hover:bg-surface-2"
                >
                  <span className="flex size-8 items-center justify-center rounded-lg bg-surface text-accent shadow-sm">
                    <tool.icon className="size-4" />
                  </span>
                  <span className="mt-2 text-xs font-medium">{t(tool.titleKey)}</span>
                  <span className="mt-0.5 line-clamp-1 text-[10px] text-muted">
                    {t(tool.descriptionKey)}
                  </span>
                </Link>
              );
            })}
            <Link
              to="/app/library?upload=1"
              className="flex flex-col rounded-lg border border-dashed border-line p-3 text-muted transition-colors hover:border-accent/40 hover:text-ink"
            >
              <span className="flex size-8 items-center justify-center rounded-lg bg-surface-2">
                <Plus className="size-4" />
              </span>
              <span className="mt-2 text-xs font-medium">{t('library.upload')}</span>
            </Link>
          </div>
        </Card>

        <Card className="p-4 sm:p-5">
          <div className="flex items-center justify-between gap-2">
            <h2 className="font-serif text-lg font-semibold">{t('app.activeJobs')}</h2>
            <Link to="/app/jobs" className="text-xs font-medium text-accent hover:underline">
              {t('app.viewAll')}
            </Link>
          </div>
          {activeJobs.length === 0 ? (
            <p className="mt-6 text-sm text-muted">{t('jobs.empty')}</p>
          ) : (
            <ul className="mt-4 space-y-3">
              {activeJobs.map((job) => (
                <li key={job.id}>
                  <Link
                    to={`/app/jobs/${job.id}`}
                    className="block rounded-lg border border-line p-3 transition-colors hover:bg-surface-2/50"
                  >
                    <div className="flex items-center justify-between gap-2 text-xs">
                      <span className="font-medium">{t(`tool.${job.kind}`)}</span>
                      <Badge tone={job.status === 'running' ? 'info' : 'neutral'}>
                        {job.status === 'running'
                          ? t('common.running')
                          : t('common.queued')}
                      </Badge>
                    </div>
                    <Progress value={job.progress} className="mt-2" />
                  </Link>
                </li>
              ))}
            </ul>
          )}
          <div className="mt-5 rounded-lg border border-accent/20 bg-accent/5 p-3 text-xs leading-relaxed text-muted">
            <p className="font-medium text-ink">{t('app.tipPrivacy')}</p>
            <p className="mt-1">{t('app.tipPrivacyBody')}</p>
          </div>
        </Card>
      </div>

      <Card className="p-4 sm:p-5">
        <div className="flex items-center justify-between gap-2">
          <h2 className="font-serif text-lg font-semibold">{t('app.recentDocuments')}</h2>
          <Link to="/app/library" className="inline-flex items-center gap-1 text-xs font-medium text-accent hover:underline">
            {t('app.viewAll')} <ArrowRight className="size-3" />
          </Link>
        </div>
        {documents.length === 0 ? (
          <div className="mt-6 flex flex-col items-center gap-3 rounded-xl border border-dashed border-line py-10 text-center">
            <p className="text-sm text-muted">{t('app.noRecent')}</p>
            <ButtonLink to="/app/library?upload=1" size="sm">
              <Upload className="size-3.5" /> {t('library.upload')}
            </ButtonLink>
          </div>
        ) : (
          <div className="mt-4 grid gap-2 sm:grid-cols-2 lg:grid-cols-3">
            {documents.map((doc) => (
              <Link
                key={doc.id}
                to={`/app/documents/${doc.id}`}
                className="flex items-center gap-3 rounded-lg border border-line p-2.5 transition-colors hover:bg-surface-2/50"
              >
                <DocumentThumb doc={doc} className="h-14 w-11 shrink-0 rounded border border-line" />
                <div className="min-w-0 flex-1">
                  <p className="truncate text-sm font-medium">{doc.name}</p>
                  <p className="mt-0.5 text-[11px] text-muted">
                    {doc.page_count > 0 ? `${doc.page_count} ${t('common.pages')} · ` : ''}
                    {formatBytes(doc.size_bytes, language)}
                  </p>
                  <div className="mt-1 flex items-center gap-1.5">
                    <DocumentStatus doc={doc} />
                    <span className="text-[10px] text-muted">
                      {formatDate(doc.created_at, language)}
                    </span>
                  </div>
                </div>
              </Link>
            ))}
          </div>
        )}
      </Card>
    </div>
  );
}

function Metric({
  icon,
  label,
  value,
  hint,
  href,
  progress,
}: {
  icon: React.ReactNode;
  label: string;
  value: string;
  hint: string;
  href?: string;
  progress?: number;
}) {
  const content = (
    <Card className="h-full p-4 transition-colors hover:border-accent/30">
      <div className="flex items-center justify-between">
        <span className="flex size-8 items-center justify-center rounded-lg bg-accent/10 text-accent">
          {icon}
        </span>
      </div>
      <p className="mt-3 text-xs font-medium text-muted">{label}</p>
      <p className="mt-1 font-serif text-2xl font-semibold tracking-tight">{value}</p>
      <p className="mt-1 line-clamp-2 text-[11px] leading-relaxed text-muted">{hint}</p>
      {progress !== undefined && (
        <Progress value={progress} className="mt-3 h-1.5" />
      )}
    </Card>
  );
  return href ? <Link to={href}>{content}</Link> : content;
}
