import { useEffect, useState } from 'react';
import { Link, useNavigate, useParams } from 'react-router-dom';
import {
  ArrowLeft,
  CheckCircle2,
  Clock,
  Copy,
  Download,
  ExternalLink,
  FileText,
  GitCompare,
  Loader2,
  RefreshCw,
  XCircle,
} from 'lucide-react';
import { api, downloadJobOutput, downloadDocument } from '@/lib/api';
import { useI18n, errorMessage } from '@/lib/i18n';
import { usePageMeta, useJobPolling } from '@/lib/hooks';
import { useToast } from '@/lib/toast';
import type { Doc, Job, JobListResponse } from '@/lib/types';
import { toolByKind } from '@/lib/tools';
import {
  Alert,
  Badge,
  Button,
  ButtonLink,
  Card,
  EmptyState,
  Progress,
  Spinner,
  Tabs,
} from '@/components/ui';
import { DocumentStatus, DocumentThumb } from '@/components/documents';
import { cn, copyText, formatBytes, formatDateTime, formatDate } from '@/lib/utils';

function jobTone(status: Job['status']): 'neutral' | 'success' | 'warning' | 'danger' | 'info' {
  if (status === 'succeeded') return 'success';
  if (status === 'failed') return 'danger';
  if (status === 'canceled') return 'warning';
  if (status === 'running') return 'info';
  return 'neutral';
}

function jobIcon(status: Job['status']) {
  if (status === 'succeeded') return CheckCircle2;
  if (status === 'failed') return XCircle;
  if (status === 'canceled') return XCircle;
  if (status === 'running') return Loader2;
  return Clock;
}

function statusLabel(t: (key: string) => string, status: Job['status']) {
  const key = {
    queued: 'jobs.statusQueued',
    running: 'jobs.statusRunning',
    succeeded: 'jobs.statusSucceeded',
    failed: 'jobs.statusFailed',
    canceled: 'jobs.statusCanceled',
  }[status];
  return t(key);
}

export function JobsPage() {
  const { t, language } = useI18n();
  const [jobs, setJobs] = useState<Job[]>([]);
  const [filter, setFilter] = useState('all');
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  usePageMeta({ title: `${t('page.jobs')} — DocForge`, noindex: true });

  const load = () => {
    const status = filter === 'all' ? '' : filter;
    api<JobListResponse>(`/jobs?limit=100${status ? `&status=${status}` : ''}`)
      .then((response) => {
        setJobs(response.jobs);
        setError('');
      })
      .catch((reason) => setError(errorMessage(t, reason)))
      .finally(() => setLoading(false));
  };

  useEffect(() => {
    setLoading(true);
    load();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [filter]);

  useEffect(() => {
    if (!jobs.some((job) => ['queued', 'running'].includes(job.status))) return;
    const timer = window.setInterval(load, 2000);
    return () => window.clearInterval(timer);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [jobs]);

  return (
    <div className="space-y-5">
      <div className="flex flex-wrap items-end justify-between gap-3">
        <div>
          <h1 className="font-serif text-2xl font-semibold tracking-tight sm:text-3xl">
            {t('jobs.title')}
          </h1>
          <p className="mt-1 text-sm text-muted">{t('jobs.subtitle')}</p>
        </div>
        <Button variant="outline" onClick={load}>
          <RefreshCw className="size-4" /> {t('common.refresh')}
        </Button>
      </div>

      <Tabs
        value={filter}
        onChange={setFilter}
        tabs={[
          { value: 'all', label: t('common.all') },
          { value: 'running', label: t('common.running') },
          { value: 'succeeded', label: t('common.succeeded') },
          { value: 'failed', label: t('common.failed') },
        ]}
      />

      {error && <Alert tone="danger">{error}</Alert>}

      {loading ? (
        <div className="flex justify-center py-20">
          <Spinner />
        </div>
      ) : jobs.length === 0 ? (
        <EmptyState
          icon={<GitCompare className="size-6" />}
          title={t('jobs.empty')}
          action={
            <ButtonLink to="/app/tools" size="sm">
              {t('nav.tools')}
            </ButtonLink>
          }
        />
      ) : (
        <div className="overflow-hidden rounded-xl border border-line bg-surface">
          <div className="hidden grid-cols-[1fr_9rem_10rem_8rem_9rem] gap-3 border-b border-line bg-surface-2/50 px-4 py-2 text-[10px] font-semibold uppercase tracking-wide text-muted md:grid">
            <span>{t('jobs.colKind')}</span>
            <span>{t('jobs.colStatus')}</span>
            <span>{t('jobs.colCreated')}</span>
            <span>{t('jobs.colProgress')}</span>
            <span className="text-right">{t('jobs.colActions')}</span>
          </div>
          {jobs.map((job) => {
            const Icon = jobIcon(job.status);
            const tool = toolByKind(job.kind);
            return (
              <Link
                key={job.id}
                to={`/app/jobs/${job.id}`}
                className="grid grid-cols-[1fr_auto] items-center gap-3 border-b border-line px-4 py-3 text-sm last:border-0 hover:bg-surface-2/40 md:grid-cols-[1fr_9rem_10rem_8rem_9rem]"
              >
                <span className="flex min-w-0 items-center gap-2">
                  <span className="flex size-8 shrink-0 items-center justify-center rounded-lg bg-accent/10 text-accent">
                    {tool ? <tool.icon className="size-4" /> : <FileText className="size-4" />}
                  </span>
                  <span className="min-w-0">
                    <span className="block truncate font-medium">
                      {tool
              ? t(tool.titleKey)
              : job.kind === 'workflow'
                ? String(job.params?.workflow_name ?? t('workflows.title'))
                : job.kind === 'batch'
                  ? t('batch.title')
                  : job.kind}
                    </span>
                    <span className="block truncate text-[10px] text-muted">{job.id}</span>
                  </span>
                </span>
                <Badge tone={jobTone(job.status)}>
                  <Icon className={cn('size-3', job.status === 'running' && 'animate-spin')} />
                  {statusLabel(t, job.status)}
                </Badge>
                <span className="hidden text-xs text-muted md:block">
                  {formatDateTime(job.created_at, language)}
                </span>
                <span className="hidden md:block">
                  <Progress value={job.progress} />
                </span>
                <span className="text-right text-xs text-accent">{t('common.details')}</span>
              </Link>
            );
          })}
        </div>
      )}
    </div>
  );
}

export function JobDetailPage() {
  const { id = '' } = useParams();
  const { t, language } = useI18n();
  const toast = useToast();
  const navigate = useNavigate();
  const { job, error, reload } = useJobPolling(id);
  const [outputs, setOutputs] = useState<Doc[]>([]);
  const [busy, setBusy] = useState(false);
  usePageMeta({ title: `${t('page.job')} — DocForge`, noindex: true });

  const outputKey = job?.output_ids.join(',') ?? '';
  useEffect(() => {
    if (!outputKey) {
      setOutputs([]);
      return;
    }
    const ids = outputKey.split(',').filter(Boolean);
    let active = true;
    Promise.all(
      ids.map((outputId) =>
        api<Doc>(`/documents/${outputId}`).catch(() => null),
      ),
    ).then((docs) => {
      if (active) setOutputs(docs.filter(Boolean) as Doc[]);
    });
    return () => {
      active = false;
    };
  }, [outputKey]);

  if (error) {
    return <Alert tone="danger">{errorMessage(t, error)}</Alert>;
  }
  if (!job) {
    return (
      <div className="flex justify-center py-20">
        <Spinner />
      </div>
    );
  }

  const tool = toolByKind(job.kind);
  const result = job.result ?? {};
  const files = Array.isArray(result.files) ? result.files : [];
  const entries = Array.isArray(result.entries) ? result.entries : [];
  const compression =
    result.original_size !== undefined && result.output_size !== undefined
      ? result
      : null;
  const workflowSteps = Array.isArray(result.steps) ? result.steps : [];
  const batchItems = Array.isArray(result.items) ? result.items : [];
  const tableSummary = Array.isArray(result.summary) ? result.summary : [];

  const cancel = async () => {
    setBusy(true);
    try {
      await api(`/jobs/${job.id}/cancel`, { method: 'POST' });
      toast.success(t('jobs.canceled'));
      reload();
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setBusy(false);
    }
  };

  return (
    <div className="space-y-5">
      <div className="flex flex-wrap items-start justify-between gap-3">
        <div>
          <Link
            to="/app/jobs"
            className="inline-flex items-center gap-1.5 text-xs text-muted hover:text-ink"
          >
            <ArrowLeft className="size-3.5" /> {t('nav.jobs')}
          </Link>
          <h1 className="mt-1 font-serif text-2xl font-semibold tracking-tight">
            {tool
              ? t(tool.titleKey)
              : job.kind === 'workflow'
                ? String(job.params?.workflow_name ?? t('workflows.title'))
                : job.kind === 'batch'
                  ? t('batch.title')
                  : job.kind}
          </h1>
          <div className="mt-1.5 flex flex-wrap items-center gap-2 text-xs text-muted">
            <Badge tone={jobTone(job.status)}>
              {statusLabel(t, job.status)}
            </Badge>
            <span>{formatDateTime(job.created_at, language)}</span>
            <button
              type="button"
              onClick={() => {
                void copyText(job.id).then(() => toast.success(t('common.copied')));
              }}
              className="inline-flex items-center gap-1 font-mono text-[10px] hover:text-ink"
            >
              <Copy className="size-3" /> {job.id}
            </button>
          </div>
        </div>
        <div className="flex gap-2">
          {['queued', 'running'].includes(job.status) && (
            <Button variant="danger" onClick={() => void cancel()} loading={busy}>
              {t('jobs.cancel')}
            </Button>
          )}
          {job.kind === 'compare' && job.input_ids.length === 2 && (
            <ButtonLink
              to={`/app/compare/${job.input_ids[0]}/${job.input_ids[1]}?job=${job.id}`}
              variant="outline"
            >
              <GitCompare className="size-4" />
              {t('tool.compare')}
            </ButtonLink>
          )}
          {job.status === 'succeeded' && job.output_ids.length > 0 && (
            <Button
              onClick={() =>
                void downloadJobOutput(job.id).catch((reason) =>
                  toast.error(t('common.error'), errorMessage(t, reason)),
                )
              }
            >
              <Download className="size-4" />
              {job.output_ids.length > 1 ? t('jobs.downloadAll') : t('jobs.download')}
            </Button>
          )}
          <Button variant="outline" onClick={reload}>
            <RefreshCw className="size-4" />
          </Button>
        </div>
      </div>

      <Card className="p-4">
        <div className="flex items-center justify-between gap-3 text-sm">
          <span className="font-medium">{statusLabel(t, job.status)}</span>
          <span className="text-xs text-muted">{job.progress}%</span>
        </div>
        <Progress value={job.progress} className="mt-2" />
        <p className="mt-2 text-[11px] text-muted">
          {job.started_at ? `${t('jobs.duration')}: ${formatDate(job.started_at, language, { hour: '2-digit', minute: '2-digit', second: '2-digit' })}` : t('jobs.autoRefresh')}
        </p>
      </Card>

      {job.status === 'failed' && (
        <Alert tone="danger" title={t('jobs.error')}>
          <p>{errorMessage(t, { code: job.error_code, message: job.error })}</p>
          {job.error_code && (
            <p className="mt-1 font-mono text-[10px] text-muted">{job.error_code}</p>
          )}
        </Alert>
      )}
      {job.status === 'canceled' && <Alert tone="warning">{t('jobs.canceled')}</Alert>}

      {workflowSteps.length > 0 && (
        <Card className="p-4">
          <h2 className="font-serif text-lg font-semibold">{t('jobs.workflowSteps')}</h2>
          <ol className="mt-3 space-y-2">
            {workflowSteps.map((step) => (
              <li key={step.index} className="rounded-lg border border-line p-3">
                <div className="flex flex-wrap items-center gap-2 text-sm">
                  <Badge tone="info">{step.index}</Badge>
                  <span className="font-medium">
                    {toolByKind(step.kind) ? t(toolByKind(step.kind)!.titleKey) : step.kind}
                  </span>
                  <span className="text-xs text-muted">
                    {t(step.mode === 'combined' ? 'workflows.modeCombined' : 'workflows.modeEach')}
                  </span>
                  <Badge tone={step.status === 'succeeded' ? 'success' : 'danger'}>
                    {step.status}
                  </Badge>
                </div>
                {step.outputs && step.outputs.length > 0 && (
                  <p className="mt-1 truncate text-xs text-muted">{step.outputs.join(', ')}</p>
                )}
                {step.error && <p className="mt-1 text-xs text-danger">{step.error}</p>}
              </li>
            ))}
          </ol>
        </Card>
      )}

      {batchItems.length > 0 && (
        <Card className="p-4">
          <div className="flex items-center justify-between gap-2">
            <h2 className="font-serif text-lg font-semibold">{t('jobs.batchResults')}</h2>
            {result.partial && <Badge tone="warning">{t('jobs.partial')}</Badge>}
          </div>
          <p className="mt-1 text-xs text-muted">
            {t('jobs.batchSummary', {
              succeeded: result.succeeded ?? 0,
              failed: result.failed ?? 0,
            })}
          </p>
          <ul className="mt-3 divide-y divide-line">
            {batchItems.map((item) => (
              <li key={item.document_id} className="flex flex-wrap items-center gap-2 py-2 text-sm">
                <span className="min-w-0 flex-1 truncate">{item.name}</span>
                <Badge tone={item.status === 'succeeded' ? 'success' : 'danger'}>
                  {item.status}
                </Badge>
                {item.error && (
                  <span className="max-w-xl truncate text-xs text-danger" title={item.error}>
                    {item.error}
                  </span>
                )}
              </li>
            ))}
          </ul>
        </Card>
      )}

      {tableSummary.length > 0 && (
        <Card className="p-4">
          <h2 className="font-serif text-lg font-semibold">{t('jobs.tablesDetected')}</h2>
          <div className="mt-3 space-y-3">
            {tableSummary.map((table) => (
              <div key={table.index} className="rounded-lg border border-line p-3">
                <p className="text-xs text-muted">
                  {t('jobs.tableSummary', {
                    index: table.index,
                    page: table.page,
                    rows: table.rows,
                    columns: table.columns,
                  })}
                </p>
                <div className="mt-2 overflow-x-auto">
                  <table className="text-xs">
                    <tbody>
                      {table.preview.slice(0, 5).map((row, rowIndex) => (
                        <tr key={rowIndex} className="border-b border-line/60">
                          {row.map((cell, cellIndex) => (
                            <td key={cellIndex} className="px-2 py-1">
                              {cell || '—'}
                            </td>
                          ))}
                        </tr>
                      ))}
                    </tbody>
                  </table>
                </div>
              </div>
            ))}
          </div>
        </Card>
      )}

      {result.repaired && (
        <Alert tone={result.source_errors ? 'warning' : 'success'}>
          {result.source_errors ? t('jobs.repairedPartial') : t('jobs.repaired')}
        </Alert>
      )}
      {result.linearized && <Alert tone="info">{t('jobs.linearized')}</Alert>}
      {result.conversion === 'succeeded' && (
        <Alert
          tone={
            result.validation === 'passed'
              ? 'success'
              : result.validation === 'failed'
                ? 'danger'
                : 'info'
          }
          title={
            result.validation === 'passed'
              ? t('tool.pdfaValidationPassed')
              : result.validation === 'failed'
                ? t('tool.pdfaValidationFailed')
                : result.validation === 'timed_out'
                  ? t('tool.pdfaValidationTimedOut')
                  : t('tool.pdfaValidationUnavailable')
          }
        >
          <p className="text-xs">
            {result.profile}
            {result.validator ? ` · ${result.validator}` : ''}
          </p>
          {result.failures && result.failures.length > 0 && (
            <ul className="mt-2 list-disc pl-4 text-xs">
              {result.failures.slice(0, 10).map((failure) => (
                <li key={failure}>{failure}</li>
              ))}
            </ul>
          )}
        </Alert>
      )}

      {compression && (
        <Card className="p-4">
          <h2 className="font-serif text-lg font-semibold">{t('jobs.compression')}</h2>
          <div className="mt-3 grid gap-2 sm:grid-cols-3">
            <Stat label={t('jobs.originalSize')} value={formatBytes(Number(compression.original_size), language)} />
            <Stat label={t('jobs.outputSize')} value={formatBytes(Number(compression.output_size), language)} />
            <Stat
              label={t('jobs.saved')}
              value={`${Math.max(0, Math.round((1 - Number(compression.ratio ?? 1)) * 100))}%`}
            />
          </div>
          {compression.target_met !== undefined && (
            <Badge tone={compression.target_met ? 'success' : 'warning'} className="mt-3">
              {compression.target_met ? t('jobs.targetMet') : t('jobs.targetMissed')}
            </Badge>
          )}
          {files.length > 0 && (
            <div className="mt-4 overflow-hidden rounded-lg border border-line">
              {files.map((file) => (
                <div
                  key={file.name}
                  className="flex flex-wrap items-center justify-between gap-2 border-b border-line px-3 py-2 text-xs last:border-0"
                >
                  <span className="min-w-0 flex-1 truncate">{file.name}</span>
                  <span className="text-muted">
                    {formatBytes(file.original_size, language)} → {formatBytes(file.output_size, language)}
                  </span>
                  <Badge tone={file.target_met === false ? 'warning' : 'neutral'}>
                    {file.mode}
                  </Badge>
                </div>
              ))}
            </div>
          )}
        </Card>
      )}

      {result.visual_summary?.truncated && <Alert tone="warning">{t('jobs.visualPartial')}</Alert>}
      {entries.length > 0 && (
        <Card className="p-4">
          <h2 className="font-serif text-lg font-semibold">{t('jobs.compareSummary')}</h2>
          <div className="mt-3 grid grid-cols-3 gap-2">
            <Stat label={t('jobs.addedLines')} value={String(result.added ?? 0)} />
            <Stat label={t('jobs.removedLines')} value={String(result.removed ?? 0)} />
            <Stat label={t('jobs.changedLines')} value={String(result.changed ?? 0)} />
          </div>
          {result.identical && <Alert tone="success" className="mt-3">{t('jobs.identical')}</Alert>}
          <div className="mt-3 max-h-96 overflow-auto rounded-lg border border-line font-mono text-[11px]">
            {entries.map((entry, index) => (
              <div
                key={index}
                className={cn(
                  'border-b border-line px-3 py-1.5 last:border-0',
                  entry.type === 'added' && 'bg-accent/5',
                  entry.type === 'removed' && 'bg-danger/5',
                  entry.type === 'changed' && 'bg-warn/5',
                )}
              >
                {entry.type === 'changed' ? (
                  <>
                    <p className="text-danger line-through">{entry.before}</p>
                    <p className="text-accent">{entry.after}</p>
                  </>
                ) : (
                  <p className={entry.type === 'added' ? 'text-accent' : 'text-danger'}>
                    {entry.type === 'added' ? '+ ' : '− '}
                    {entry.text}
                  </p>
                )}
              </div>
            ))}
          </div>
        </Card>
      )}

      {result.verification !== undefined && (
        <Alert
          tone={result.verification?.terms_found?.length ? 'danger' : 'success'}
          title={
            result.verification?.terms_found?.length
              ? t('jobs.termsFound')
              : t('jobs.redactionVerified')
          }
        >
          {result.verification?.text_checked ? (
            <div className="space-y-1 text-xs">
              <p>Checked: {result.verification.terms_found?.length ?? 0} terms found</p>
              {(result.verification.terms_found?.length ?? 0) > 0 && (
                <div className="flex flex-wrap gap-1.5">
                  {result.verification.terms_found!.map((term) => (
                    <Badge key={term} tone="danger">{term}</Badge>
                  ))}
                </div>
              )}
            </div>
          ) : (
            t('jobs.redactionUnverified')
          )}
        </Alert>
      )}

      {outputs.length > 0 && (
        <Card className="p-4">
          <h2 className="font-serif text-lg font-semibold">{t('jobs.outputs')}</h2>
          <div className="mt-3 grid gap-2 sm:grid-cols-2">
            {outputs.map((doc) => (
              <div key={doc.id} className="flex items-center gap-3 rounded-lg border border-line p-2">
                <DocumentThumb doc={doc} className="h-14 w-11 rounded border border-line" />
                <div className="min-w-0 flex-1">
                  <p className="truncate text-sm font-medium">{doc.name}</p>
                  <p className="text-[10px] text-muted">
                    {doc.page_count > 0 ? `${doc.page_count}p · ` : ''}
                    {formatBytes(doc.size_bytes, language)}
                  </p>
                  <DocumentStatus doc={doc} />
                </div>
                <div className="flex flex-col gap-1">
                  <Button
                    variant="ghost"
                    size="sm"
                    onClick={() =>
                      void downloadDocument(doc.id, doc.name).catch((reason) =>
                        toast.error(t('common.error'), errorMessage(t, reason)),
                      )
                    }
                  >
                    <Download className="size-3.5" />
                  </Button>
                  <Button variant="ghost" size="sm" onClick={() => navigate(`/app/documents/${doc.id}`)}>
                    <ExternalLink className="size-3.5" />
                  </Button>
                </div>
              </div>
            ))}
          </div>
        </Card>
      )}

      <details className="rounded-xl border border-line bg-surface p-4 text-xs">
        <summary className="cursor-pointer font-medium">{t('jobs.details')}</summary>
        <dl className="mt-3 grid gap-2 sm:grid-cols-2">
          <div>
            <dt className="text-[10px] uppercase tracking-wide text-muted">ID</dt>
            <dd className="font-mono text-[11px]">{job.id}</dd>
          </div>
          <div>
            <dt className="text-[10px] uppercase tracking-wide text-muted">Kind</dt>
            <dd className="font-mono text-[11px]">{job.kind}</dd>
          </div>
          <div>
            <dt className="text-[10px] uppercase tracking-wide text-muted">{t('common.status')}</dt>
            <dd>{statusLabel(t, job.status)}</dd>
          </div>
          <div>
            <dt className="text-[10px] uppercase tracking-wide text-muted">{t('common.date')}</dt>
            <dd>{formatDateTime(job.created_at, language)}</dd>
          </div>
          {job.finished_at && (
            <div>
              <dt className="text-[10px] uppercase tracking-wide text-muted">Finished</dt>
              <dd>{formatDateTime(job.finished_at, language)}</dd>
            </div>
          )}
          <div>
            <dt className="text-[10px] uppercase tracking-wide text-muted">Inputs / Outputs</dt>
            <dd>{job.input_ids.length} / {job.output_ids.length}</dd>
          </div>
        </dl>
      </details>
    </div>
  );
}

function Stat({ label, value }: { label: string; value: string }) {
  return (
    <div className="rounded-lg border border-line bg-surface-2/40 px-3 py-2">
      <p className="text-[10px] font-medium uppercase tracking-wide text-muted">{label}</p>
      <p className="mt-0.5 font-serif text-lg font-semibold">{value}</p>
    </div>
  );
}
