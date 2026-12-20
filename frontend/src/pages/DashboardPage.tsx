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
import type { Doc, DocumentListResponse, Job, JobListResponse, OverviewStats } from '@/lib/types';
import { popularTools, toolByKind } from '@/lib/tools';
import { Alert, Badge, ButtonLink, Card, Progress } from '@/components/ui';
import { DocumentStatus, DocumentThumb } from '@/components/documents';
import { OnboardingChecklist } from '@/components/onboarding';
import { formatBytes, formatDate } from '@/lib/utils';

export function DashboardPage() {
  const { t, language } = useI18n();
  const { user, storageUsed, documentCount, refresh } = useAuth();
  const [documents, setDocuments] = useState<Doc[]>([]);
  const [jobs, setJobs] = useState<Job[]>([]);
  const [stats, setStats] = useState<OverviewStats | null>(null);
  const [error, setError] = useState('');
  usePageMeta({ title: `${t('page.overview')} — DocForge`, noindex: true });

  const load = () => {
    setError('');
    void api<DocumentListResponse>('/documents?limit=6&sort=created_desc')
      .then((response) => setDocuments(response.documents))
      .catch((reason) => setError(reason instanceof Error ? reason.message : t('common.error')));
    void api<JobListResponse>('/jobs?limit=5')
      .then((response) => setJobs(response.jobs))
      .catch((reason) => setError(reason instanceof Error ? reason.message : t('common.error')));
    void api<OverviewStats>('/stats/overview')
      .then(setStats)
      .catch((reason) => setError(reason instanceof Error ? reason.message : t('common.error')));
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
  const quota = stats?.storage_quota ?? user?.storage_quota_bytes ?? 1;
  const effectiveStorage = stats?.storage_used ?? storageUsed;
  const effectiveDocuments = stats?.document_count ?? documentCount;
  const usedPercent = Math.min(100, (effectiveStorage / quota) * 100);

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

      {error && <Alert tone="danger">{error}</Alert>}

      {user && stats && (
        <OnboardingChecklist
          userId={user.id}
          documents={effectiveDocuments}
          jobs={jobs.length}
          twoFactor={user.totp_enabled}
        />
      )}

      <div className="grid grid-cols-2 gap-3 lg:grid-cols-4">
        <Metric
          icon={<FileText className="size-4" />}
          label={t('app.metricsDocuments')}
          value={String(effectiveDocuments)}
          hint={t('library.allFiles')}
          href="/app/library"
        />
        <Metric
          icon={<HardDrive className="size-4" />}
          label={t('app.metricsStorage')}
          value={formatBytes(effectiveStorage, language)}
          hint={t('settings.usedOf', {
            used: formatBytes(effectiveStorage, language),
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
          label={t('common.succeeded')}
          value={String(stats?.jobs?.succeeded ?? 0)}
          hint={`${stats?.jobs?.failed ?? 0} ${t('common.failed').toLowerCase()}`}
          href="/app/jobs"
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
                    <Progress value={job.progress} className="mt-2" label={t('common.progress')} />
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

      <div className="grid gap-5 lg:grid-cols-[1.35fr_0.65fr]">
        <ActivityChart stats={stats} />
        <FormatBreakdown stats={stats} />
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

function ActivityChart({ stats }: { stats: OverviewStats | null }) {
  const { t, language } = useI18n();
  const activity = stats?.activity ?? [];
  const max = Math.max(
    1,
    ...activity.map((entry) => Math.max(entry.documents, entry.jobs)),
  );
  const width = 620;
  const height = 170;
  const chartHeight = 112;
  const step = activity.length > 0 ? width / activity.length : width;
  const barWidth = Math.min(18, step * 0.28);
  const hasActivity = activity.some((entry) => entry.documents + entry.jobs > 0);
  return (
    <Card className="p-4 sm:p-5">
      <div className="flex flex-wrap items-center justify-between gap-2">
        <h2 className="font-serif text-lg font-semibold">{t('app.activity')}</h2>
        <div className="flex items-center gap-3 text-[10px] text-muted">
          <span className="inline-flex items-center gap-1.5">
            <span className="size-2 rounded-full bg-accent" />
            {t('app.documentsAdded')}
          </span>
          <span className="inline-flex items-center gap-1.5">
            <span className="size-2 rounded-full bg-warn" />
            {t('app.jobsStarted')}
          </span>
        </div>
      </div>
      {!hasActivity ? (
        <p className="mt-8 text-sm text-muted">{t('app.noActivity')}</p>
      ) : (
        <svg
          viewBox={`0 0 ${width} ${height}`}
          className="mt-4 w-full"
          role="img"
          aria-label={t('app.activity')}
        >
          {[0.25, 0.5, 0.75, 1].map((fraction) => (
            <line
              key={fraction}
              x1={0}
              x2={width}
              y1={chartHeight * fraction + 12}
              y2={chartHeight * fraction + 12}
              stroke="var(--line)"
              strokeDasharray="2 4"
            />
          ))}
          {activity.map((entry, index) => {
            const x = index * step + step / 2;
            const docsHeight = (entry.documents / max) * chartHeight;
            const jobsHeight = (entry.jobs / max) * chartHeight;
            return (
              <g key={entry.day}>
                <rect
                  x={x - barWidth - 2}
                  y={chartHeight - docsHeight + 12}
                  width={barWidth}
                  height={docsHeight}
                  rx={3}
                  fill="var(--accent)"
                  opacity={0.85}
                >
                  <title>{`${entry.day}: ${entry.documents} ${t('app.documentsAdded')}`}</title>
                </rect>
                <rect
                  x={x + 2}
                  y={chartHeight - jobsHeight + 12}
                  width={barWidth}
                  height={jobsHeight}
                  rx={3}
                  fill="var(--warn)"
                  opacity={0.7}
                >
                  <title>{`${entry.day}: ${entry.jobs} ${t('app.jobsStarted')}`}</title>
                </rect>
                {index % 2 === 0 && (
                  <text
                    x={x}
                    y={height - 8}
                    textAnchor="middle"
                    fill="var(--muted)"
                    fontSize="9"
                  >
                    {new Intl.DateTimeFormat(
                      language === 'ro' ? 'ro-RO' : 'en-GB',
                      { day: '2-digit', month: 'short' },
                    ).format(new Date(`${entry.day}T00:00:00Z`))}
                  </text>
                )}
              </g>
            );
          })}
        </svg>
      )}
    </Card>
  );
}

function FormatBreakdown({ stats }: { stats: OverviewStats | null }) {
  const { t, language } = useI18n();
  const types = [
    { key: 'pdf', label: t('app.pdf'), color: 'var(--accent)' },
    { key: 'image', label: t('app.images'), color: '#b45309' },
    { key: 'office', label: t('app.office'), color: '#6366f1' },
    { key: 'text', label: t('app.text'), color: '#64748b' },
  ];
  const totalBytes = Math.max(
    1,
    types.reduce((total, type) => total + (stats?.types?.[type.key]?.bytes ?? 0), 0),
  );
  const totalCount = types.reduce(
    (total, type) => total + (stats?.types?.[type.key]?.count ?? 0),
    0,
  );
  return (
    <Card className="p-4 sm:p-5">
      <h2 className="font-serif text-lg font-semibold">{t('app.byType')}</h2>
      {totalCount === 0 ? (
        <p className="mt-8 text-sm text-muted">{t('app.noRecent')}</p>
      ) : (
        <>
          <div className="mt-4 flex h-3 overflow-hidden rounded-full bg-surface-2">
            {types.map((type) => {
              const bytes = stats?.types?.[type.key]?.bytes ?? 0;
              return bytes > 0 ? (
                <span
                  key={type.key}
                  style={{ width: `${(bytes / totalBytes) * 100}%`, background: type.color }}
                  title={`${type.label}: ${formatBytes(bytes, language)}`}
                />
              ) : null;
            })}
          </div>
          <ul className="mt-4 space-y-2">
            {types.map((type) => {
              const count = stats?.types?.[type.key]?.count ?? 0;
              const bytes = stats?.types?.[type.key]?.bytes ?? 0;
              return (
                <li key={type.key} className="flex items-center gap-2 text-xs">
                  <span className="size-2 rounded-full" style={{ background: type.color }} />
                  <span className="flex-1">{type.label}</span>
                  <span className="text-muted">{count}</span>
                  <span className="w-20 text-right text-muted">
                    {formatBytes(bytes, language)}
                  </span>
                </li>
              );
            })}
          </ul>
        </>
      )}
    </Card>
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
    <Card className="h-full p-3 transition-colors hover:border-accent/30 sm:p-4">
      <div className="flex items-center justify-between">
        <span className="flex size-8 items-center justify-center rounded-lg bg-accent/10 text-accent">
          {icon}
        </span>
      </div>
      <p className="mt-2 truncate text-xs font-medium text-muted sm:mt-3">{label}</p>
      <p className="mt-1 truncate font-serif text-xl font-semibold tracking-tight sm:text-2xl">{value}</p>
      <p className="mt-1 line-clamp-2 text-[11px] leading-relaxed text-muted">{hint}</p>
      {progress !== undefined && (
        <Progress value={progress} className="mt-3 h-1.5" />
      )}
    </Card>
  );
  return href ? <Link to={href}>{content}</Link> : content;
}
