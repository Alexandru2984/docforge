import { useEffect, useMemo, useRef, useState } from 'react';
import { Link, useNavigate, useParams } from 'react-router-dom';
import {
  ArrowLeft,
  ChevronLeft,
  ChevronRight,
  Copy,
  FilePlus2,
  GripVertical,
  RotateCw,
  Trash2,
} from 'lucide-react';
import type { PDFDocumentProxy } from 'pdfjs-dist';
import { api } from '@/lib/api';
import { usePageMeta } from '@/lib/hooks';
import { errorMessage, useI18n } from '@/lib/i18n';
import { openPdf } from '@/lib/pdf';
import { useToast } from '@/lib/toast';
import type { Doc, Job } from '@/lib/types';
import {
  Alert,
  Button,
  ButtonLink,
  Card,
  Checkbox,
  Field,
  Input,
  Spinner,
} from '@/components/ui';
import { PdfPageThumb } from '@/components/pdf-page';

interface PlanItem {
  id: string;
  source: number | null;
  rotate: number;
  crop: boolean;
}

function newItem(source: number | null): PlanItem {
  return {
    id: crypto.randomUUID(),
    source,
    rotate: 0,
    crop: false,
  };
}

export function OrganizePage() {
  const { id = '' } = useParams();
  const { t } = useI18n();
  const navigate = useNavigate();
  const toast = useToast();
  const [doc, setDoc] = useState<Doc | null>(null);
  const [pdf, setPdf] = useState<PDFDocumentProxy | null>(null);
  const [plan, setPlan] = useState<PlanItem[]>([]);
  const [cropMargin, setCropMargin] = useState(5);
  const [confirm, setConfirm] = useState(false);
  const [busy, setBusy] = useState(false);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  const dragIndex = useRef<number | null>(null);
  usePageMeta({ title: 'Organize pages — DocForge', noindex: true });

  useEffect(() => {
    let active = true;
    setLoading(true);
    api<Doc>(`/documents/${id}`)
      .then((value) => {
        if (!active) return;
        setDoc(value);
        setPlan(
          Array.from({ length: value.page_count }, (_, index) => newItem(index + 1)),
        );
        setError('');
      })
      .catch((reason) => active && setError(errorMessage(t, reason)))
      .finally(() => active && setLoading(false));
    return () => {
      active = false;
    };
  }, [id, t]);

  useEffect(() => {
    if (!doc || doc.mime !== 'application/pdf' || doc.status !== 'ready') return;
    let active = true;
    const task = openPdf(doc.download_url);
    task.promise
      .then((document) => active && setPdf(document))
      .catch(() => active && setError(t('organize.loadError')));
    return () => {
      active = false;
      void task.destroy();
    };
  }, [doc, t]);

  const signatures = doc?.analysis.signatures ?? [];
  const outputPages = plan.length;
  const cropped = useMemo(() => plan.filter((item) => item.crop).length, [plan]);

  const update = (index: number, patch: Partial<PlanItem>) => {
    setPlan((current) =>
      current.map((item, itemIndex) =>
        itemIndex === index ? { ...item, ...patch } : item,
      ),
    );
  };

  const move = (from: number, to: number) => {
    if (to < 0 || to >= plan.length || from === to) return;
    setPlan((current) => {
      const next = [...current];
      const [moved] = next.splice(from, 1);
      next.splice(to, 0, moved);
      return next;
    });
  };

  const remove = (index: number) => {
    setPlan((current) => current.filter((_, itemIndex) => itemIndex !== index));
  };

  const duplicate = (index: number) => {
    setPlan((current) => {
      const copy = { ...current[index], id: crypto.randomUUID() };
      const next = [...current];
      next.splice(index + 1, 0, copy);
      return next;
    });
  };

  const insertBlank = (index: number) => {
    setPlan((current) => {
      const next = [...current];
      next.splice(index + 1, 0, newItem(null));
      return next;
    });
  };

  const run = async () => {
    if (!doc || plan.length === 0) return;
    if (signatures.length > 0 && !confirm) {
      toast.error(t('common.error'), t('organize.confirmRequired'));
      return;
    }
    setBusy(true);
    try {
      const pages = plan.map((item) =>
        item.source === null
          ? { blank: true }
          : {
              source: item.source,
              ...(item.rotate ? { rotate: item.rotate } : {}),
              ...(item.crop ? { crop_mm: cropMargin } : {}),
            },
      );
      const response = await api<{ job: Job }>('/jobs', {
        method: 'POST',
        json: {
          kind: 'organize',
          document_ids: [doc.id],
          params: { pages },
          confirm_signatures: confirm,
        },
      });
      navigate(`/app/jobs/${response.job.id}`);
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setBusy(false);
    }
  };

  if (loading) {
    return (
      <div className="flex min-h-96 items-center justify-center">
        <Spinner className="size-6" />
      </div>
    );
  }

  if (!doc || error) {
    return (
      <Alert tone="danger" title={t('common.error')}>
        {error || t('error.notFound')}
        <Button
          variant="ghost"
          size="sm"
          className="ml-2"
          onClick={() => navigate('/app/library')}
        >
          {t('viewer.backToLibrary')}
        </Button>
      </Alert>
    );
  }

  if (doc.mime !== 'application/pdf' || doc.status !== 'ready' || doc.analysis.encrypted) {
    return (
      <Alert tone="warning" title={t('organize.unavailable')}>
        {doc.analysis.encrypted ? t('viewer.encrypted') : t('organize.pdfOnly')}
        <div className="mt-3 flex gap-2">
          <ButtonLink to={`/app/documents/${doc.id}`} variant="outline" size="sm">
            {t('organize.openDocument')}
          </ButtonLink>
          {doc.analysis.encrypted && (
            <ButtonLink to={`/app/tools/decrypt?doc=${doc.id}`} size="sm">
              {t('viewer.unlock')}
            </ButtonLink>
          )}
        </div>
      </Alert>
    );
  }

  const stem = doc.name.replace(/\.[^.]+$/, '');

  return (
    <div className="space-y-4">
      <div className="flex flex-wrap items-start justify-between gap-3">
        <div>
          <Link
            to={`/app/documents/${doc.id}`}
            className="inline-flex items-center gap-1.5 text-xs font-medium text-muted hover:text-ink"
          >
            <ArrowLeft className="size-3.5" />
            {t('organize.back')}
          </Link>
          <h1 className="mt-1 font-serif text-2xl font-semibold tracking-tight">
            {t('organize.title')}
          </h1>
          <p className="mt-1 max-w-2xl text-sm text-muted">
            {t('organize.subtitle', { name: doc.name })}
          </p>
        </div>
        <div className="flex flex-wrap items-center gap-2">
          <ButtonLink to={`/app/documents/${doc.id}`} variant="outline">
            {t('common.cancel')}
          </ButtonLink>
          <Button onClick={() => void run()} disabled={busy || plan.length === 0}>
            {busy ? <Spinner className="size-4" /> : null}
            {t('organize.run')}
          </Button>
        </div>
      </div>

      {signatures.length > 0 && (
        <Alert tone="warning" title={t('viewer.signatures')}>
          <p>{t('organize.signatureWarning')}</p>
          <div className="mt-3">
            <Checkbox
              checked={confirm}
              onChange={setConfirm}
              label={t('organize.confirmSignatures')}
            />
          </div>
        </Alert>
      )}

      <div className="grid gap-4 lg:grid-cols-[1fr_280px]">
        <Card className="p-4">
          <div className="flex flex-wrap items-center justify-between gap-3">
            <div>
              <h2 className="font-serif text-lg font-semibold">
                {t('organize.pages')}
              </h2>
              <p className="mt-0.5 text-xs text-muted">
                {t('organize.summary', {
                  pages: outputPages,
                  cropped,
                })}
              </p>
            </div>
            <Button
              variant="outline"
              size="sm"
              onClick={() => insertBlank(plan.length - 1)}
            >
              <FilePlus2 className="size-4" />
              {t('organize.addBlank')}
            </Button>
          </div>

          {!pdf ? (
            <div className="mt-6 flex items-center gap-2 text-sm text-muted">
              <Spinner /> {t('common.loading')}
            </div>
          ) : plan.length === 0 ? (
            <div className="mt-6 rounded-xl border border-dashed border-line p-8 text-center">
              <p className="text-sm text-muted">{t('organize.empty')}</p>
            </div>
          ) : (
            <div className="mt-4 grid grid-cols-2 gap-3 sm:grid-cols-3 md:grid-cols-4 xl:grid-cols-5">
              {plan.map((item, index) => (
                <div
                  key={item.id}
                  draggable
                  onDragStart={() => {
                    dragIndex.current = index;
                  }}
                  onDragOver={(event) => event.preventDefault()}
                  onDrop={(event) => {
                    event.preventDefault();
                    if (dragIndex.current !== null)
                      move(dragIndex.current, index);
                    dragIndex.current = null;
                  }}
                  className="group relative rounded-xl border border-line bg-surface-2/40 p-2"
                >
                  <div className="flex items-center justify-between gap-1">
                    <span className="inline-flex items-center gap-1 text-[10px] font-medium text-muted">
                      <GripVertical className="size-3 cursor-grab" />
                      {item.source === null
                        ? t('organize.blank')
                        : t('organize.source', { page: item.source })}
                    </span>
                    <div className="flex items-center gap-0.5">
                      {item.rotate > 0 && (
                        <span className="rounded bg-accent/10 px-1 text-[9px] font-semibold text-accent">
                          {item.rotate}°
                        </span>
                      )}
                      {item.crop && (
                        <span className="rounded bg-warn/10 px-1 text-[9px] font-semibold text-warn">
                          {t('organize.cropBadge')}
                        </span>
                      )}
                    </div>
                  </div>
                  <div className="mt-1.5 overflow-hidden rounded-lg border border-line bg-white">
                    {item.source === null ? (
                      <div className="flex aspect-[3/4] items-center justify-center bg-surface-2 text-xs text-muted">
                        {t('organize.blank')}
                      </div>
                    ) : (
                      <PdfPageThumb pdf={pdf} pageNumber={item.source} scale={0.2} />
                    )}
                  </div>
                  <div className="mt-2 flex flex-wrap items-center justify-between gap-1">
                    <div className="flex items-center gap-0.5">
                      <Button
                        variant="ghost"
                        size="icon"
                        aria-label={t('organize.moveLeft')}
                        className="size-7"
                        disabled={index === 0}
                        onClick={() => move(index, index - 1)}
                      >
                        <ChevronLeft className="size-3.5" />
                      </Button>
                      <Button
                        variant="ghost"
                        size="icon"
                        aria-label={t('organize.moveRight')}
                        className="size-7"
                        disabled={index === plan.length - 1}
                        onClick={() => move(index, index + 1)}
                      >
                        <ChevronRight className="size-3.5" />
                      </Button>
                    </div>
                    <div className="flex items-center gap-0.5">
                      <Button
                        variant="ghost"
                        size="icon"
                        aria-label={t('organize.rotate')}
                        className="size-7"
                        onClick={() =>
                          update(index, { rotate: (item.rotate + 90) % 360 })
                        }
                      >
                        <RotateCw className="size-3.5" />
                      </Button>
                      <Button
                        variant="ghost"
                        size="icon"
                        aria-label={t('organize.crop')}
                        className="size-7"
                        onClick={() => update(index, { crop: !item.crop })}
                      >
                        <span className="text-[10px] font-semibold">⌗</span>
                      </Button>
                      <Button
                        variant="ghost"
                        size="icon"
                        aria-label={t('organize.duplicate')}
                        className="size-7"
                        onClick={() => duplicate(index)}
                      >
                        <Copy className="size-3.5" />
                      </Button>
                      <Button
                        variant="ghost"
                        size="icon"
                        aria-label={t('organize.remove')}
                        className="size-7 text-danger"
                        onClick={() => remove(index)}
                      >
                        <Trash2 className="size-3.5" />
                      </Button>
                    </div>
                  </div>
                  <Button
                    variant="ghost"
                    size="icon"
                    aria-label={t('organize.insertAfter')}
                    className="absolute -right-2 top-1/2 hidden size-6 -translate-y-1/2 rounded-full border border-line bg-surface shadow-sm group-hover:flex"
                    onClick={() => insertBlank(index)}
                  >
                    <FilePlus2 className="size-3" />
                  </Button>
                </div>
              ))}
            </div>
          )}
        </Card>

        <div className="space-y-3">
          <Card className="p-4">
            <h2 className="font-serif text-lg font-semibold">{t('organize.options')}</h2>
            <div className="mt-3 space-y-3">
              <Field label={t('organize.cropMargin')}>
                <Input
                  type="number"
                  min={0}
                  max={200}
                  step={1}
                  value={cropMargin}
                  onChange={(event) =>
                    setCropMargin(Math.max(0, Math.min(200, Number(event.target.value) || 0)))
                  }
                />
              </Field>
              <p className="text-xs leading-relaxed text-muted">
                {t('organize.cropHint')}
              </p>
              <div className="rounded-lg border border-line bg-surface-2/40 px-3 py-2 text-xs">
                <p className="font-medium">{t('organize.output')}</p>
                <p className="mt-0.5 break-all font-mono text-[11px] text-muted">
                  {stem}-organized.pdf
                </p>
              </div>
            </div>
          </Card>

          <Card className="p-4">
            <h2 className="font-serif text-lg font-semibold">{t('organize.how')}</h2>
            <ol className="mt-2 list-decimal space-y-1.5 pl-4 text-xs leading-relaxed text-muted">
              <li>{t('organize.how1')}</li>
              <li>{t('organize.how2')}</li>
              <li>{t('organize.how3')}</li>
            </ol>
          </Card>

          <div className="flex gap-2">
            <Button
              variant="outline"
              className="flex-1"
              onClick={() =>
                setPlan(
                  Array.from({ length: doc.page_count }, (_, index) =>
                    newItem(index + 1),
                  ),
                )
              }
            >
              {t('organize.reset')}
            </Button>
            <Button className="flex-1" onClick={() => void run()} disabled={busy || plan.length === 0}>
              {busy ? <Spinner className="size-4" /> : null}
              {t('organize.run')}
            </Button>
          </div>
        </div>
      </div>
    </div>
  );
}
