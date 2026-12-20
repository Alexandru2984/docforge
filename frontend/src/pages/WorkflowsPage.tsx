import { useState } from 'react';
import { Link, useNavigate } from 'react-router-dom';
import { ArrowRight, Copy, Play, Plus, Trash2, Workflow as WorkflowIcon } from 'lucide-react';
import { api } from '@/lib/api';
import { useAsync, usePageMeta } from '@/lib/hooks';
import { errorMessage, useI18n } from '@/lib/i18n';
import { useToast } from '@/lib/toast';
import type { Workflow } from '@/lib/types';
import { defaultParams, workflowTemplates } from '@/lib/workflows';
import {
  Alert,
  Badge,
  Button,
  ButtonLink,
  Card,
  Dialog,
  EmptyState,
  Spinner,
} from '@/components/ui';

export function WorkflowsPage() {
  const { t } = useI18n();
  const navigate = useNavigate();
  const toast = useToast();
  const [busy, setBusy] = useState('');
  const [deleting, setDeleting] = useState<Workflow | null>(null);
  const { data, loading, error, reload } = useAsync(
    () => api<{ workflows: Workflow[] }>('/workflows'),
    [],
  );
  usePageMeta({ title: `${t('page.workflows')} — DocForge`, noindex: true });

  const create = async (name: string, steps: Workflow['steps']) => {
    setBusy(name);
    try {
      const response = await api<{ workflow: Workflow }>('/workflows', {
        method: 'POST',
        json: { name, description: '', steps },
      });
      toast.success(t('workflows.created'));
      navigate(`/app/workflows/${response.workflow.id}`);
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setBusy('');
    }
  };

  const duplicate = async (workflow: Workflow) => {
    setBusy(workflow.id);
    try {
      await api(`/workflows/${workflow.id}/duplicate`, { method: 'POST' });
      toast.success(t('workflows.duplicated'));
      reload();
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setBusy('');
    }
  };

  const remove = async () => {
    if (!deleting) return;
    try {
      await api(`/workflows/${deleting.id}`, { method: 'DELETE' });
      toast.success(t('workflows.deleted'));
      setDeleting(null);
      reload();
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    }
  };

  return (
    <div className="space-y-5">
      <div className="flex flex-wrap items-start justify-between gap-3">
        <div>
          <p className="text-xs font-semibold uppercase tracking-[0.18em] text-accent">
            {t('workflows.kicker')}
          </p>
          <h1 className="mt-1 font-serif text-3xl font-semibold tracking-tight">
            {t('workflows.title')}
          </h1>
          <p className="mt-2 max-w-2xl text-sm leading-relaxed text-muted">
            {t('workflows.subtitle')}
          </p>
        </div>
        <Button
          onClick={() =>
            void create(t('workflows.untitled'), [
              {
                kind: 'compress',
                mode: 'each',
                params: defaultParams('compress'),
              },
            ])
          }
          disabled={Boolean(busy)}
        >
          {busy === t('workflows.untitled') ? (
            <Spinner className="size-4" />
          ) : (
            <Plus className="size-4" />
          )}
          {t('workflows.createBlank')}
        </Button>
      </div>

      {error ? (
        <Alert tone="danger" title={t('common.error')}>
          {errorMessage(t, error)}
        </Alert>
      ) : null}

      <Card className="p-4">
        <h2 className="font-serif text-lg font-semibold">{t('workflows.templates')}</h2>
        <p className="mt-1 text-xs text-muted">{t('workflows.templatesHint')}</p>
        <div className="mt-3 grid gap-2 sm:grid-cols-2 lg:grid-cols-3">
          {workflowTemplates.map((template) => (
            <button
              key={template.id}
              type="button"
              onClick={() =>
                void create(t(template.nameKey), template.steps)
              }
              disabled={Boolean(busy)}
              className="group rounded-xl border border-line bg-surface-2/40 p-3 text-left transition-colors hover:border-accent/40 hover:bg-accent/5 disabled:opacity-60"
            >
              <p className="flex items-center gap-1.5 text-sm font-medium">
                <WorkflowIcon className="size-4 text-accent" />
                {t(template.nameKey)}
                {busy === t(template.nameKey) && <Spinner className="size-3" />}
              </p>
              <p className="mt-1 text-xs leading-relaxed text-muted">
                {t(template.descriptionKey)}
              </p>
              <span className="mt-2 inline-flex items-center gap-1 text-[11px] font-medium text-accent">
                {template.steps.length} {t('workflows.steps')}
                <ArrowRight className="size-3 transition-transform group-hover:translate-x-0.5" />
              </span>
            </button>
          ))}
        </div>
      </Card>

      {loading ? (
        <div className="flex min-h-40 items-center justify-center">
          <Spinner className="size-6" />
        </div>
      ) : (data?.workflows.length ?? 0) === 0 ? (
        <EmptyState
          icon={<WorkflowIcon className="size-6" />}
          title={t('workflows.empty')}
          description={t('workflows.emptyBody')}
          action={
            <Button
              onClick={() =>
                void create(t('workflows.untitled'), [
                  {
                    kind: 'compress',
                    mode: 'each',
                    params: defaultParams('compress'),
                  },
                ])
              }
            >
              <Plus className="size-4" />
              {t('workflows.createBlank')}
            </Button>
          }
        />
      ) : (
        <div className="grid gap-3 lg:grid-cols-2">
          {(data?.workflows ?? []).map((workflow) => (
            <Card key={workflow.id} className="flex flex-col p-4">
              <div className="flex items-start justify-between gap-3">
                <div className="min-w-0">
                  <Link
                    to={`/app/workflows/${workflow.id}`}
                    className="font-serif text-lg font-semibold hover:text-accent"
                  >
                    {workflow.name}
                  </Link>
                  <p className="mt-1 line-clamp-2 text-xs leading-relaxed text-muted">
                    {workflow.description || t('workflows.noDescription')}
                  </p>
                </div>
                <span className="shrink-0 rounded-full border border-line px-2 py-0.5 text-[10px] text-muted">
                  {workflow.steps.length} {t('workflows.steps')}
                </span>
              </div>
              {workflow.steps.length > 0 && (
                <div className="mt-3 flex flex-wrap items-center gap-1 text-[11px]">
                  {workflow.steps.slice(0, 6).map((step, index) => (
                    <span key={`${step.kind}-${index}`} className="inline-flex items-center gap-1">
                      <Badge>{t(`tool.${step.kind}`)}</Badge>
                      {index < Math.min(5, workflow.steps.length - 1) && (
                        <ArrowRight className="size-3 text-muted" />
                      )}
                    </span>
                  ))}
                  {workflow.steps.length > 6 && (
                    <span className="text-muted">+{workflow.steps.length - 6}</span>
                  )}
                </div>
              )}
              <div className="mt-4 flex flex-wrap items-center gap-1.5">
                <ButtonLink to={`/app/workflows/${workflow.id}`} size="sm" variant="outline">
                  {t('common.edit')}
                </ButtonLink>
                <ButtonLink
                  to={`/app/workflows/${workflow.id}?run=1`}
                  size="sm"
                >
                  <Play className="size-3.5" />
                  {t('workflows.run')}
                </ButtonLink>
                <Button
                  size="sm"
                  variant="ghost"
                  onClick={() => void duplicate(workflow)}
                  disabled={Boolean(busy)}
                >
                  <Copy className="size-3.5" />
                  {t('workflows.duplicate')}
                </Button>
                <Button
                  size="sm"
                  variant="ghost"
                  className="text-danger"
                  onClick={() => setDeleting(workflow)}
                >
                  <Trash2 className="size-3.5" />
                  {t('common.delete')}
                </Button>
              </div>
            </Card>
          ))}
        </div>
      )}

      <Dialog
        open={Boolean(deleting)}
        onClose={() => setDeleting(null)}
        title={t('workflows.deleteTitle')}
        description={t('workflows.deleteBody')}
        footer={
          <>
            <Button variant="ghost" onClick={() => setDeleting(null)}>
              {t('common.cancel')}
            </Button>
            <Button variant="danger" onClick={() => void remove()}>
              {t('common.delete')}
            </Button>
          </>
        }
      >
        <p className="text-sm">{deleting?.name}</p>
      </Dialog>
    </div>
  );
}
