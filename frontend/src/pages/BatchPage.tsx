import { useMemo, useState } from 'react';
import { useNavigate } from 'react-router-dom';
import { Layers, Play, RefreshCw } from 'lucide-react';
import { api } from '@/lib/api';
import { useAsync, usePageMeta } from '@/lib/hooks';
import { errorMessage, useI18n } from '@/lib/i18n';
import { useToast } from '@/lib/toast';
import type { Doc, Folder, Job, WorkflowCapability } from '@/lib/types';
import { toolByKind } from '@/lib/tools';
import { defaultParams, workflowKinds } from '@/lib/workflows';
import { ParamFields } from '@/components/workflow-fields';
import {
  Alert,
  Button,
  Card,
  Checkbox,
  Field,
  Select,
  Spinner,
} from '@/components/ui';

export function BatchPage() {
  const { t } = useI18n();
  const navigate = useNavigate();
  const toast = useToast();
  const [kind, setKind] = useState('compress');
  const [params, setParams] = useState<Record<string, unknown>>(
    defaultParams('compress'),
  );
  const [selected, setSelected] = useState<Set<string>>(new Set());
  const [folderId, setFolderId] = useState('');
  const [confirm, setConfirm] = useState(false);
  const [starting, setStarting] = useState(false);
  usePageMeta({ title: `${t('page.batch')} — DocForge`, noindex: true });

  const capabilities = useAsync(
    () => api<{ steps: WorkflowCapability[] }>('/workflows/capabilities'),
    [],
  );
  const documents = useAsync(
    () => api<{ documents: Doc[] }>('/documents?limit=100&sort=created_desc'),
    [],
  );
  const folders = useAsync(() => api<{ folders: Folder[] }>('/folders'), []);

  const batchKinds = useMemo(() => {
    const allowed = new Set(
      (capabilities.data?.steps ?? [])
        .filter((step) => step.batch)
        .map((step) => step.kind),
    );
    return workflowKinds.filter((item) => allowed.has(item));
  }, [capabilities.data]);
  const docs = (documents.data?.documents ?? []).filter((doc) => {
    if (doc.status !== 'ready' || doc.is_trashed) return false;
    if (kind === 'images_to_pdf') return doc.mime.startsWith('image/');
    if (kind === 'office_to_pdf') {
      return (
        doc.mime.includes('word') ||
        doc.mime.includes('spreadsheet') ||
        doc.mime.includes('presentation') ||
        doc.mime.includes('opendocument') ||
        doc.mime === 'text/plain' ||
        doc.mime === 'application/rtf'
      );
    }
    return doc.mime === 'application/pdf';
  });
  const selectedDocs = docs.filter((doc) => selected.has(doc.id));
  const signed = selectedDocs.some(
    (doc) => (doc.analysis.signatures?.length ?? 0) > 0,
  );
  const tool = toolByKind(kind);
  const invalid = selectedDocs.length === 0 || selectedDocs.length > 10;

  const run = async () => {
    if (invalid) {
      toast.error(t('common.error'), t('batch.selectRange'));
      return;
    }
    if (signed && !confirm) {
      toast.error(t('common.error'), t('workflows.confirmRequired'));
      return;
    }
    setStarting(true);
    try {
      const response = await api<{ job: Job }>('/batch', {
        method: 'POST',
        json: {
          kind,
          document_ids: selectedDocs.map((doc) => doc.id),
          params,
          folder_id: folderId || undefined,
          confirm_signatures: confirm || !signed,
        },
      });
      toast.success(t('batch.started'));
      navigate(`/app/jobs/${response.job.id}`);
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setStarting(false);
    }
  };

  return (
    <div className="space-y-5">
      <div>
        <p className="text-xs font-semibold uppercase tracking-[0.18em] text-accent">
          {t('batch.kicker')}
        </p>
        <h1 className="mt-1 font-serif text-3xl font-semibold tracking-tight">
          {t('batch.title')}
        </h1>
        <p className="mt-2 max-w-2xl text-sm leading-relaxed text-muted">
          {t('batch.subtitle')}
        </p>
      </div>

      {capabilities.error || documents.error ? (
        <Alert tone="danger" title={t('common.error')}>
          {errorMessage(t, capabilities.error ?? documents.error)}
        </Alert>
      ) : null}

      <div className="grid gap-4 lg:grid-cols-[1fr_320px]">
        <Card className="space-y-4 p-4">
          <div className="grid gap-3 sm:grid-cols-2">
            <Field label={t('batch.operation')}>
              <Select
                value={kind}
                onChange={(event) => {
                  const next = event.target.value;
                  setKind(next);
                  setParams(defaultParams(next));
                }}
              >
                {batchKinds.map((item) => (
                  <option key={item} value={item}>
                    {t(`tool.${item}`)}
                  </option>
                ))}
              </Select>
            </Field>
            <div className="flex items-end">
              <p className="text-xs leading-relaxed text-muted">
                {tool ? t(tool.descriptionKey) : ''}
              </p>
            </div>
          </div>

          <div>
            <h2 className="font-serif text-lg font-semibold">{t('batch.options')}</h2>
            <p className="mt-1 text-xs text-muted">{t('batch.optionsHint')}</p>
            <div className="mt-3">
              <ParamFields kind={kind} params={params} onChange={setParams} />
            </div>
          </div>

          <div>
            <div className="flex items-center justify-between gap-2">
              <div>
                <h2 className="font-serif text-lg font-semibold">
                  {t('batch.documents')}
                </h2>
                <p className="mt-1 text-xs text-muted">
                  {selectedDocs.length} / 10 {t('workflows.selected')}
                </p>
              </div>
              <div className="flex gap-1">
                <Button
                  variant="ghost"
                  size="sm"
                  onClick={() => setSelected(new Set(docs.slice(0, 10).map((doc) => doc.id)))}
                >
                  {t('common.all')}
                </Button>
                <Button variant="ghost" size="sm" onClick={() => setSelected(new Set())}>
                  {t('common.none')}
                </Button>
              </div>
            </div>
            <div className="mt-3 max-h-80 space-y-1 overflow-y-auto rounded-xl border border-line p-2">
              {documents.loading ? (
                <div className="flex items-center gap-2 p-3 text-sm text-muted">
                  <Spinner /> {t('common.loading')}
                </div>
              ) : docs.length === 0 ? (
                <p className="p-3 text-sm text-muted">{t('workflows.noDocuments')}</p>
              ) : (
                docs.map((doc) => (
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
          </div>
        </Card>

        <div className="space-y-3">
          <Card className="p-4">
            <h2 className="font-serif text-lg font-semibold">{t('batch.run')}</h2>
            <div className="mt-3 space-y-3">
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
                disabled={starting || invalid}
              >
                {starting ? <Spinner className="size-4" /> : <Play className="size-4" />}
                {t('batch.start')}
              </Button>
              <p className="text-[11px] leading-relaxed text-muted">
                {t('batch.limitHint')}
              </p>
            </div>
          </Card>
          <Card className="p-4">
            <h2 className="flex items-center gap-2 font-serif text-lg font-semibold">
              <Layers className="size-4 text-accent" />
              {t('batch.how')}
            </h2>
            <p className="mt-2 text-xs leading-relaxed text-muted">
              {t('batch.howBody')}
            </p>
            <Button
              variant="ghost"
              size="sm"
              className="mt-2"
              onClick={() => {
                documents.reload();
                capabilities.reload();
              }}
            >
              <RefreshCw className="size-3.5" />
              {t('common.refresh')}
            </Button>
          </Card>
        </div>
      </div>
    </div>
  );
}
