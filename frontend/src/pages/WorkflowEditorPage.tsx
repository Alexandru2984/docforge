import { useEffect, useMemo, useState } from 'react';
import { Link, useNavigate, useParams, useSearchParams } from 'react-router-dom';
import {
  ArrowDown,
  ArrowLeft,
  ArrowUp,
  CheckCircle2,
  Play,
  Plus,
  Save,
  Trash2,
  Workflow as WorkflowIcon,
} from 'lucide-react';
import { api } from '@/lib/api';
import { useAsync, usePageMeta } from '@/lib/hooks';
import { errorMessage, useI18n } from '@/lib/i18n';
import { useToast } from '@/lib/toast';
import type { Doc, Folder, Job, Workflow, WorkflowRun, WorkflowStep } from '@/lib/types';
import { toolByKind } from '@/lib/tools';
import { defaultParams, workflowKinds } from '@/lib/workflows';
import {
  Alert,
  Badge,
  Button,
  Card,
  Checkbox,
  Field,
  Input,
  Select,
  Spinner,
} from '@/components/ui';
import { WorkflowStepFields } from '@/components/workflow-fields';
import { formatDateTime, uid } from '@/lib/utils';

type KeyedStep = WorkflowStep & { _key: string };

function withKeys(list: WorkflowStep[]): KeyedStep[] {
  return list.map((step) => ({ ...step, _key: uid() }));
}

function stripKeys(list: KeyedStep[]): WorkflowStep[] {
  return list.map(({ _key: _, ...step }) => step);
}

export function WorkflowEditorPage() {
  const { id = '' } = useParams();
  const [searchParams] = useSearchParams();
  const navigate = useNavigate();
  const { t, language } = useI18n();
  const toast = useToast();
  const [name, setName] = useState('');
  const [description, setDescription] = useState('');
  const [steps, setSteps] = useState<KeyedStep[]>([]);
  const [dirty, setDirty] = useState(false);
  const [newKind, setNewKind] = useState('ocr');
  const [saving, setSaving] = useState(false);
  const [validating, setValidating] = useState(false);
  const [validation, setValidation] = useState<string>('');
  const [selected, setSelected] = useState<Set<string>>(new Set());
  const [folderId, setFolderId] = useState('');
  const [confirm, setConfirm] = useState(false);
  const [starting, setStarting] = useState(false);
  const [runNonce, setRunNonce] = useState(0);
  usePageMeta({ title: `${t('page.workflowEditor')} — DocForge`, noindex: true });

  const workflow = useAsync(
    () => api<{ workflow: Workflow }>(`/workflows/${id}`),
    [id],
  );
  const documents = useAsync(
    () => api<{ documents: Doc[] }>('/documents?limit=100&sort=created_desc'),
    [],
  );
  const folders = useAsync(() => api<{ folders: Folder[] }>('/folders'), []);
  const runs = useAsync(
    () => api<{ runs: WorkflowRun[] }>(`/workflows/${id}/runs?limit=20`),
    [id, runNonce],
  );

  useEffect(() => {
    if (!workflow.data) return;
    setName(workflow.data.workflow.name);
    setDescription(workflow.data.workflow.description);
    setSteps(withKeys(workflow.data.workflow.steps));
    setDirty(false);
  }, [workflow.data]);

  useEffect(() => {
    const handler = (event: BeforeUnloadEvent) => {
      if (!dirty) return;
      event.preventDefault();
      event.returnValue = '';
    };
    window.addEventListener('beforeunload', handler);
    return () => window.removeEventListener('beforeunload', handler);
  }, [dirty]);

  useEffect(() => {
    if (searchParams.get('run') === '1') {
      window.setTimeout(() => {
        document.getElementById('workflow-run')?.scrollIntoView({
          behavior: 'smooth',
          block: 'start',
        });
      }, 100);
    }
  }, [searchParams]);

  const selectedDocs = useMemo(
    () => (documents.data?.documents ?? []).filter((doc) => selected.has(doc.id)),
    [documents.data, selected],
  );
  const signed = selectedDocs.some(
    (doc) => (doc.analysis.signatures?.length ?? 0) > 0,
  );
  const availableDocs = (documents.data?.documents ?? []).filter(
    (doc) => doc.status === 'ready' && !doc.is_trashed,
  );

  const updateStep = (index: number, step: WorkflowStep) => {
    setDirty(true);
    setSteps((current) =>
      current.map((item, i) => (i === index ? { ...step, _key: item._key } : item)),
    );
  };

  const move = (index: number, delta: number) => {
    const target = index + delta;
    if (target < 0 || target >= steps.length) return;
    setDirty(true);
    setSteps((current) => {
      const next = [...current];
      const [moved] = next.splice(index, 1);
      next.splice(target, 0, moved);
      return next;
    });
  };

  const save = async () => {
    setSaving(true);
    try {
      const response = await api<{ workflow: Workflow }>(`/workflows/${id}`, {
        method: 'PATCH',
        json: { name, description, steps: stripKeys(steps) },
      });
      toast.success(t('workflows.saved'));
      setDirty(false);
      workflow.setData({ workflow: response.workflow });
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setSaving(false);
    }
  };

  const validate = async () => {
    setValidating(true);
    setValidation('');
    try {
      const response = await api<{
        summary: { steps: number; operations: number };
      }>('/workflows/validate', {
        method: 'POST',
        json: {
          steps: stripKeys(steps),
          document_ids: selectedDocs.length ? selectedDocs.map((doc) => doc.id) : [availableDocs[0]?.id].filter(Boolean),
        },
      });
      setValidation(
        t('workflows.valid', {
          steps: response.summary.steps,
          operations: response.summary.operations,
        }),
      );
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setValidating(false);
    }
  };

  const run = async () => {
    if (selectedDocs.length === 0) {
      toast.error(t('common.error'), t('workflows.selectDocs'));
      return;
    }
    if (signed && !confirm) {
      toast.error(t('common.error'), t('workflows.confirmRequired'));
      return;
    }
    setStarting(true);
    try {
      const response = await api<{ job: Job }>(`/workflows/${id}/run`, {
        method: 'POST',
        json: {
          document_ids: selectedDocs.map((doc) => doc.id),
          folder_id: folderId || undefined,
          confirm_signatures: confirm || !signed,
        },
      });
      toast.success(t('workflows.started'));
      navigate(`/app/jobs/${response.job.id}`);
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setStarting(false);
    }
  };

  if (workflow.loading) {
    return (
      <div className="flex min-h-96 items-center justify-center">
        <Spinner className="size-6" />
      </div>
    );
  }
  if (workflow.error || !workflow.data) {
    return (
      <Alert tone="danger" title={t('common.error')}>
        {errorMessage(t, workflow.error)}
      </Alert>
    );
  }

  return (
    <div className="space-y-5">
      <div className="flex flex-wrap items-start justify-between gap-3">
        <div>
          <Link
            to="/app/workflows"
            className="inline-flex items-center gap-1.5 text-xs font-medium text-muted hover:text-ink"
          >
            <ArrowLeft className="size-3.5" />
            {t('workflows.back')}
          </Link>
          <h1 className="mt-1 flex items-center gap-2 font-serif text-3xl font-semibold tracking-tight">
            <WorkflowIcon className="size-6 text-accent" />
            {t('workflows.editor')}
          </h1>
          <p className="mt-1 text-sm text-muted">{t('workflows.editorHint')}</p>
        </div>
        <div className="flex flex-wrap gap-2">
          <Button variant="outline" onClick={() => void validate()} disabled={validating || steps.length === 0}>
            {validating ? <Spinner className="size-4" /> : <CheckCircle2 className="size-4" />}
            {t('workflows.validate')}
          </Button>
          <Button onClick={() => void save()} disabled={saving}>
            {saving ? <Spinner className="size-4" /> : <Save className="size-4" />}
            {t('common.save')}
          </Button>
        </div>
      </div>

      {validation && <Alert tone="success">{validation}</Alert>}
      {runs.data?.runs.some((runItem) => runItem.status === 'failed') && (
        <Alert tone="warning" title={t('workflows.lastFailure')}>
          {t('workflows.lastFailureHint')}
        </Alert>
      )}

      <Card className="p-4">
        <div className="grid gap-3 md:grid-cols-2">
          <Field label={t('workflows.name')}>
            <Input
              value={name}
              onChange={(event) => {
                setDirty(true);
                setName(event.target.value);
              }}
              maxLength={120}
            />
          </Field>
          <Field label={t('workflows.description')}>
            <Input
              value={description}
              onChange={(event) => {
                setDirty(true);
                setDescription(event.target.value);
              }}
              maxLength={2000}
              placeholder={t('workflows.descriptionPlaceholder')}
            />
          </Field>
        </div>
      </Card>

      <Card className="p-4">
        <div className="flex flex-wrap items-center justify-between gap-3">
          <div>
            <h2 className="font-serif text-lg font-semibold">{t('workflows.stepsTitle')}</h2>
            <p className="mt-1 text-xs text-muted">{t('workflows.stepsHint')}</p>
          </div>
          <div className="flex items-center gap-2">
            <Select value={newKind} onChange={(event) => setNewKind(event.target.value)}>
              {workflowKinds.map((kind) => (
                <option key={kind} value={kind}>
                  {t(`tool.${kind}`)}
                </option>
              ))}
            </Select>
            <Button
              variant="outline"
              onClick={() => {
                const combined = newKind === 'merge' || newKind === 'images_to_pdf';
                setDirty(true);
                setSteps((current) => [
                  ...current,
                  {
                    _key: uid(),
                    kind: newKind,
                    mode: combined ? 'combined' : 'each',
                    params: defaultParams(newKind),
                  },
                ]);
              }}
            >
              <Plus className="size-4" />
              {t('workflows.addStep')}
            </Button>
          </div>
        </div>

        {steps.length === 0 ? (
          <p className="mt-6 rounded-xl border border-dashed border-line p-6 text-center text-sm text-muted">
            {t('workflows.noSteps')}
          </p>
        ) : (
          <ol className="mt-4 space-y-3">
            {steps.map((step, index) => {
              const capability = workflowKinds.includes(step.kind as (typeof workflowKinds)[number]);
              const tool = toolByKind(step.kind);
              return (
                <li key={step._key} className="rounded-xl border border-line bg-surface-2/30 p-3">
                  <div className="flex flex-wrap items-center gap-2">
                    <span className="flex size-7 shrink-0 items-center justify-center rounded-full bg-accent/10 text-xs font-semibold text-accent">
                      {index + 1}
                    </span>
                    <Select
                      value={step.kind}
                      onChange={(event) => {
                        const kind = event.target.value;
                        const combined = kind === 'merge' || kind === 'images_to_pdf';
                        updateStep(index, {
                          kind,
                          mode: combined ? 'combined' : 'each',
                          params: defaultParams(kind),
                        });
                      }}
                      className="max-w-64"
                    >
                      {workflowKinds.map((kind) => (
                        <option key={kind} value={kind}>
                          {t(`tool.${kind}`)}
                        </option>
                      ))}
                    </Select>
                    <Select
                      value={step.mode}
                      onChange={(event) =>
                        updateStep(index, {
                          ...step,
                          mode: event.target.value as 'each' | 'combined',
                        })
                      }
                      className="max-w-44"
                    >
                      <option value="each">{t('workflows.modeEach')}</option>
                      <option value="combined">{t('workflows.modeCombined')}</option>
                    </Select>
                    <span className="text-xs text-muted">
                      {capability && tool ? t(tool.descriptionKey) : ''}
                    </span>
                    <div className="ml-auto flex items-center gap-1">
                      <Button
                        variant="ghost"
                        size="icon"
                        aria-label={t('workflows.moveUp')}
                        disabled={index === 0}
                        onClick={() => move(index, -1)}
                      >
                        <ArrowUp className="size-4" />
                      </Button>
                      <Button
                        variant="ghost"
                        size="icon"
                        aria-label={t('workflows.moveDown')}
                        disabled={index === steps.length - 1}
                        onClick={() => move(index, 1)}
                      >
                        <ArrowDown className="size-4" />
                      </Button>
                      <Button
                        variant="ghost"
                        size="icon"
                        className="text-danger"
                        aria-label={t('workflows.removeStep')}
                        onClick={() => {
                          setDirty(true);
                          setSteps((current) =>
                            current.filter((_, itemIndex) => itemIndex !== index),
                          );
                        }}
                      >
                        <Trash2 className="size-4" />
                      </Button>
                    </div>
                  </div>
                  <div className="mt-3">
                    <WorkflowStepFields
                      step={step}
                      onChange={(params) => updateStep(index, { ...step, params })}
                    />
                  </div>
                </li>
              );
            })}
          </ol>
        )}
      </Card>

      <Card className="p-4" id="workflow-run">
        <h2 className="font-serif text-lg font-semibold">{t('workflows.runTitle')}</h2>
        <p className="mt-1 text-xs text-muted">{t('workflows.runHint')}</p>
        <div className="mt-3 grid gap-4 lg:grid-cols-[1fr_260px]">
          <div className="max-h-72 space-y-1 overflow-y-auto rounded-xl border border-line p-2">
            {availableDocs.length === 0 ? (
              <p className="p-3 text-sm text-muted">{t('workflows.noDocuments')}</p>
            ) : (
              availableDocs.map((doc) => (
                <Checkbox
                  key={doc.id}
                  checked={selected.has(doc.id)}
                  onChange={(checked) =>
                    setSelected((current) => {
                      const next = new Set(current);
                      if (checked) next.add(doc.id);
                      else next.delete(doc.id);
                      return next;
                    })
                  }
                  label={doc.name}
                  description={`${doc.page_count} ${t('common.pages')}`}
                />
              ))
            )}
          </div>
          <div className="space-y-3">
            <Field label={t('workflows.folder')}>
              <Select value={folderId} onChange={(event) => setFolderId(event.target.value)}>
                <option value="">{t('workflows.noFolder')}</option>
                {(folders.data?.folders ?? []).map((folder) => (
                  <option key={folder.id} value={folder.id}>
                    {folder.name}
                  </option>
                ))}
              </Select>
            </Field>
            {signed && (
              <Alert tone="warning">
                <p>{t('workflows.signatureWarning')}</p>
                <Checkbox
                  checked={confirm}
                  onChange={setConfirm}
                  label={t('workflows.confirmSignatures')}
                />
              </Alert>
            )}
            <Button
              className="w-full"
              onClick={() => void run()}
              disabled={starting || selectedDocs.length === 0 || steps.length === 0}
            >
              {starting ? <Spinner className="size-4" /> : <Play className="size-4" />}
              {t('workflows.start')}
            </Button>
            <p className="text-[11px] text-muted">
              {selectedDocs.length} {t('workflows.selected')}
            </p>
          </div>
        </div>
      </Card>

      <Card className="p-4">
        <div className="flex items-center justify-between gap-2">
          <h2 className="font-serif text-lg font-semibold">{t('workflows.history')}</h2>
          <Button
            variant="ghost"
            size="sm"
            onClick={() => {
              setRunNonce((value) => value + 1);
            }}
          >
            {t('common.refresh')}
          </Button>
        </div>
        {runs.loading ? (
          <div className="mt-3 flex items-center gap-2 text-sm text-muted">
            <Spinner /> {t('common.loading')}
          </div>
        ) : (runs.data?.runs.length ?? 0) === 0 ? (
          <p className="mt-3 text-sm text-muted">{t('workflows.noRuns')}</p>
        ) : (
          <ul className="mt-3 divide-y divide-line">
            {runs.data!.runs.map((runItem) => (
              <li key={runItem.id} className="flex flex-wrap items-center gap-2 py-2 text-sm">
                <Badge
                  tone={
                    runItem.status === 'succeeded'
                      ? 'success'
                      : runItem.status === 'failed'
                        ? 'danger'
                        : runItem.status === 'canceled'
                          ? 'warning'
                          : 'info'
                  }
                >
                  {t(`common.${runItem.status}`)}
                </Badge>
                <span className="text-xs text-muted">
                  {formatDateTime(runItem.created_at, language)}
                </span>
                {runItem.progress > 0 && runItem.progress < 100 && (
                  <span className="text-xs text-muted">{runItem.progress}%</span>
                )}
                {runItem.error && (
                  <span className="max-w-xl truncate text-xs text-danger" title={runItem.error}>
                    {runItem.error}
                  </span>
                )}
                <Link
                  to={`/app/jobs/${runItem.id}`}
                  className="ml-auto text-xs font-medium text-accent hover:underline"
                >
                  {t('workflows.viewJob')}
                </Link>
              </li>
            ))}
          </ul>
        )}
      </Card>
    </div>
  );
}
