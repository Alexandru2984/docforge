import { useEffect, useMemo, useRef, useState, type PointerEvent as ReactPointerEvent } from 'react';
import { Link, useNavigate, useParams } from 'react-router-dom';
import { ArrowLeft, Highlighter, Trash2 } from 'lucide-react';
import { api } from '@/lib/api';
import { usePageMeta } from '@/lib/hooks';
import { errorMessage, useI18n } from '@/lib/i18n';
import { useToast } from '@/lib/toast';
import type { PDFDocumentProxy, PDFPageProxy } from 'pdfjs-dist';
import { openPdf } from '@/lib/pdf';
import { PdfPageCanvas } from '@/components/pdf-page';
import type { Doc, Job } from '@/lib/types';
import {
  Alert,
  Badge,
  Button,
  ButtonLink,
  Card,
  Checkbox,
  Dialog,
  EmptyState,
  Field,
  Input,
  Select,
  Spinner,
  Textarea,
} from '@/components/ui';

type Annotation = NonNullable<Doc['analysis']['annotations']>[number];
type Rect = { x: number; y: number; w: number; h: number };
type Point = Pick<Rect, 'x' | 'y'>;
const initialRect = { x: 10, y: 10, w: 50, h: 5 };
const clamp = (value: number, min: number, max: number) => Math.min(max, Math.max(min, value));

export function AnnotationsPage() {
  const { id = '' } = useParams();
  const { t } = useI18n();
  const navigate = useNavigate();
  const toast = useToast();
  const [doc, setDoc] = useState<Doc | null>(null);
  const [selected, setSelected] = useState<Set<string>>(new Set());
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  const [busy, setBusy] = useState(false);
  const [addOpen, setAddOpen] = useState(false);
  const [kind, setKind] = useState('highlight');
  const [page, setPage] = useState(1);
  const [rect, setRect] = useState(initialRect);
  const [editing, setEditing] = useState<Annotation | null>(null);
  const [contents, setContents] = useState('');
  const [color, setColor] = useState('#facc15');
  const [borderWidth, setBorderWidth] = useState(2);
  const [opacity, setOpacity] = useState(100);
  const [confirm, setConfirm] = useState(false);
  const [pdf, setPdf] = useState<PDFDocumentProxy | null>(null);
  const [pdfPage, setPdfPage] = useState<PDFPageProxy | null>(null);
  const [previewError, setPreviewError] = useState(false);
  const previewRef = useRef<HTMLDivElement>(null);
  const previewDrag = useRef<{ point: Point; rect: Rect; mode: 'draw' | 'move' | 'resize' } | null>(null);

  useEffect(() => {
    if (!addOpen || !doc) {
      setPdf(null);
      return;
    }
    let active = true;
    const task = openPdf(doc.download_url);
    task.promise
      .then(async (document) => {
        if (!active) return;
        setPdf(document);
      })
      .catch(() => { if (active) setPreviewError(true); });
    return () => {
      active = false;
      void task.destroy();
    };
  }, [addOpen, doc]);

  useEffect(() => {
    let active = true;
    setPdfPage(null);
    if (pdf && Number.isInteger(page) && page >= 1 && page <= pdf.numPages) {
      void pdf.getPage(page).then((value) => {
        if (!active) return;
        if (editing) {
          const viewport = value.getViewport({ scale: 1 });
          const [a, b] = viewport.convertToViewportPoint(editing.rect[0], editing.rect[1]);
          const [c, d] = viewport.convertToViewportPoint(editing.rect[2], editing.rect[3]);
          setRect({
            x: 100 * Math.min(a, c) / viewport.width,
            y: 100 * Math.min(b, d) / viewport.height,
            w: 100 * Math.abs(a - c) / viewport.width,
            h: 100 * Math.abs(b - d) / viewport.height,
          });
        }
        setPdfPage(value);
      }).catch(() => { if (active) setPreviewError(true); });
    }
    return () => { active = false; };
  }, [pdf, page, editing]);

  const previewPoint = (event: ReactPointerEvent<HTMLDivElement>) => {
    const rect = previewRef.current?.getBoundingClientRect();
    if (!rect) return { x: 0, y: 0 };
    return {
      x: Math.max(0, Math.min(100, ((event.clientX - rect.left) / rect.width) * 100)),
      y: Math.max(0, Math.min(100, ((event.clientY - rect.top) / rect.height) * 100)),
    };
  };

  const previewDown = (event: ReactPointerEvent<HTMLDivElement>) => {
    const point = previewPoint(event);
    const target = event.target as HTMLElement;
    const mode = target.dataset.resize ? 'resize' : target.dataset.move ? 'move' : 'draw';
    if (editing && mode === 'draw') return;
    previewDrag.current = { point, rect, mode };
    if (mode === 'draw') {
      setRect({ x: clamp(point.x, 0, 99.5), y: clamp(point.y, 0, 99.5), w: 0.5, h: 0.5 });
    }
    event.currentTarget.setPointerCapture(event.pointerId);
  };

  const previewMove = (event: ReactPointerEvent<HTMLDivElement>) => {
    if (!previewDrag.current) return;
    const point = previewPoint(event);
    const { point: start, rect: initial, mode } = previewDrag.current;
    if (mode === 'move') {
      setRect({
        ...initial,
        x: clamp(initial.x + point.x - start.x, 0, 100 - initial.w),
        y: clamp(initial.y + point.y - start.y, 0, 100 - initial.h),
      });
      return;
    }
    if (mode === 'resize') {
      setRect({
        ...initial,
        w: clamp(initial.w + point.x - start.x, 0.5, 100 - initial.x),
        h: clamp(initial.h + point.y - start.y, 0.5, 100 - initial.y),
      });
      return;
    }
    setRect({
      x: Math.min(start.x, point.x),
      y: Math.min(start.y, point.y),
      w: Math.max(0.5, Math.abs(point.x - start.x)),
      h: Math.max(0.5, Math.abs(point.y - start.y)),
    });
  };

  const previewUp = () => {
    previewDrag.current = null;
  };
  usePageMeta({ title: `${t('page.annotations')} — DocForge`, noindex: true });

  useEffect(() => {
    api<Doc>(`/documents/${id}`)
      .then((value) => {
        setDoc(value);
        setError('');
      })
      .catch((reason) => setError(errorMessage(t, reason)))
      .finally(() => setLoading(false));
  }, [id, t]);

  const viewport = pdfPage?.pageNumber === page ? pdfPage.getViewport({ scale: 1 }) : null;
  const annotations = doc?.analysis.annotations ?? [];
  const editable = useMemo(
    () => annotations.filter((item) => !item.widget),
    [annotations],
  );
  const widgets = annotations.length - editable.length;
  const key = (item: { page: number; index: number }) => `${item.page}:${item.index}`;

  const openAnnotation = (item: Annotation | null) => {
    setEditing(item);
    setKind(item?.subtype.toLowerCase() ?? 'highlight');
    setPage(item?.page ?? 1);
    setRect(initialRect);
    setContents(item?.contents ?? '');
    setColor(item?.color ?? '#facc15');
    setBorderWidth(item?.border_width ?? 2);
    setOpacity(Math.round((item?.opacity ?? 1) * 100));
    setConfirm(false);
    setPreviewError(false);
    setAddOpen(true);
  };
  const validRect = rect.x >= 0 && rect.y >= 0 && rect.w > 0 && rect.h > 0
    && rect.x + rect.w <= 100.0001 && rect.y + rect.h <= 100.0001;
  const add = async () => {
    if (!doc || !viewport || !validRect) return;
    const [a, b] = viewport.convertToPdfPoint(rect.x * viewport.width / 100, rect.y * viewport.height / 100);
    const [c, d] = viewport.convertToPdfPoint((rect.x + rect.w) * viewport.width / 100,
      (rect.y + rect.h) * viewport.height / 100);
    setBusy(true);
    try {
      const response = await api<{ job: Job }>('/jobs', {
        method: 'POST',
        json: {
          kind: 'add_annotations',
          document_ids: [doc.id],
          params: {
            items: [
              {
                page,
                type: kind,
                rect: [Math.min(a, c), Math.min(b, d), Math.max(a, c), Math.max(b, d)],
                index: editing?.index,
                color,
                opacity: opacity / 100,
                contents,
                border_width: borderWidth,
              },
            ],
          },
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

  const [confirmDeleteSignatures, setConfirmDeleteSignatures] = useState(false);

  const remove = async () => {
    if (!doc || selected.size === 0) return;
    if ((doc.analysis.signatures?.length ?? 0) > 0 && !confirmDeleteSignatures) {
      toast.error(t('common.error'), t('tool.confirmSignatures'));
      return;
    }
    setBusy(true);
    try {
      const items = editable
        .filter((item) => selected.has(key(item)))
        .map((item) => ({ page: item.page, index: item.index }));
      const response = await api<{ job: Job }>('/jobs', {
        method: 'POST',
        json: {
          kind: 'delete_annotations',
          document_ids: [doc.id],
          params: { items },
          confirm_signatures: confirmDeleteSignatures,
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
    return <Alert tone="danger">{error || t('error.notFound')}</Alert>;
  }

  return (
    <div className="space-y-4">
      <div className="flex flex-wrap items-start justify-between gap-3">
        <div>
          <Link
            to={`/app/documents/${doc.id}`}
            className="inline-flex items-center gap-1.5 text-xs text-muted hover:text-ink"
          >
            <ArrowLeft className="size-3.5" />
            {t('annotations.back')}
          </Link>
          <h1 className="mt-1 flex items-center gap-2 font-serif text-2xl font-semibold">
            <Highlighter className="size-5 text-accent" />
            {t('annotations.title')}
          </h1>
          <p className="mt-1 max-w-2xl text-sm text-muted">
            {t('annotations.subtitle', { name: doc.name })}
          </p>
        </div>
        <div className="flex flex-wrap gap-2">
          <Button variant="outline" onClick={() => openAnnotation(null)}>
            <Highlighter className="size-4" />
            {t('annotations.add')}
          </Button>
          <ButtonLink to={`/app/documents/${doc.id}`} variant="outline">
            {t('common.cancel')}
          </ButtonLink>
          <Button
            variant="danger"
            onClick={() => void remove()}
            disabled={busy || selected.size === 0 || ((doc.analysis.signatures?.length ?? 0) > 0 && !confirmDeleteSignatures)}
          >
            <Trash2 className="size-4" />
            {t('annotations.delete')}
          </Button>
        </div>
      </div>

      <Alert tone="info">{t('annotations.distinction')}</Alert>
      {(doc.analysis.signatures?.length ?? 0) > 0 && selected.size > 0 && (
        <Alert tone="warning">
          <label className="flex cursor-pointer items-center gap-2 text-xs font-medium">
            <input
              type="checkbox"
              checked={confirmDeleteSignatures}
              onChange={(event) => setConfirmDeleteSignatures(event.target.checked)}
              className="size-4 accent-accent"
            />
            {t('tool.confirmSignatures')}
          </label>
        </Alert>
      )}
      {widgets > 0 && (
        <Alert tone="warning" title={t('annotations.widgets')}>
          {t('annotations.widgetsBody')}
          <ButtonLink to={`/app/tools/flatten_forms?doc=${doc.id}`} size="sm" className="mt-2">
            {t('tool.flatten_forms')}
          </ButtonLink>
        </Alert>
      )}

      {editable.length === 0 ? (
        <EmptyState
          icon={<Highlighter className="size-6" />}
          title={t('annotations.empty')}
          description={t('annotations.emptyBody')}
        />
      ) : (
        <Card className="p-4">
          <div className="flex flex-wrap items-center justify-between gap-2">
            <h2 className="font-serif text-lg font-semibold">
              {editable.length} {t('annotations.count')}
            </h2>
            <div className="flex gap-1">
              <Button
                variant="ghost"
                size="sm"
                onClick={() => setSelected(new Set(editable.map(key)))}
              >
                {t('common.all')}
              </Button>
              <Button variant="ghost" size="sm" onClick={() => setSelected(new Set())}>
                {t('common.none')}
              </Button>
            </div>
          </div>
          <div className="mt-3 space-y-1">
            {editable.map((item) => (
              <div key={key(item)} className="flex items-start justify-between gap-2">
              <Checkbox
                checked={selected.has(key(item))}
                onChange={(checked) =>
                  setSelected((current) => {
                    const next = new Set(current);
                    if (checked) next.add(key(item));
                    else next.delete(key(item));
                    return next;
                  })
                }
                label={
                  <span className="flex flex-wrap items-center gap-2">
                    <Badge>{item.subtype || 'annotation'}</Badge>
                    <span>{t('annotations.page', { page: item.page })}</span>
                    {(item.title || item.name) && (
                      <span className="text-muted">{item.title || item.name}</span>
                    )}
                  </span>
                }
                description={item.contents || undefined}
              />
              {['Square', 'Text'].includes(item.subtype) && item.rect.length === 4 && (
                <Button variant="outline" size="sm" onClick={() => openAnnotation(item)}>
                  {t('annotations.edit')}
                </Button>
              )}
              </div>
            ))}
          </div>
        </Card>
      )}

      <Dialog
        open={addOpen}
        onClose={() => setAddOpen(false)}
        title={t(editing ? 'annotations.edit' : 'annotations.addTitle')}
        description={t(editing ? 'annotations.editHint' : 'annotations.addHint')}
        footer={
          <>
            <Button variant="ghost" onClick={() => setAddOpen(false)}>
              {t('common.cancel')}
            </Button>
            <Button onClick={() => void add()} disabled={busy || !viewport || !validRect}>
              {t(editing ? 'common.save' : 'annotations.add')}
            </Button>
          </>
        }
      >
        <div className="space-y-3">
          <div className="grid gap-3 sm:grid-cols-2">
            <Field label={t('annotations.type')}>
              <Select value={kind} disabled={Boolean(editing)} onChange={(event) => setKind(event.target.value)}>
                {['highlight', 'underline', 'strikeout', 'text', 'freetext', 'square', 'line', 'ink', 'stamp'].map((item) => (
                  <option key={item} value={item}>
                    {item}
                  </option>
                ))}
              </Select>
            </Field>
            <Field label={t('annotations.pageLabel')}>
              <Input
                type="number"
                disabled={Boolean(editing)}
                min={1}
                max={doc.page_count}
                value={page}
                onChange={(event) => setPage(Number(event.target.value))}
              />
            </Field>
          </div>
          <div className="rounded-xl border border-line bg-surface-2/40 p-2">
            <p className="mb-2 text-xs text-muted">{t('annotations.previewHint')}</p>
            {pdf && viewport ? (
              <div
                ref={previewRef}
                className="relative mx-auto cursor-crosshair touch-none overflow-hidden bg-white"
                style={{ width: 420, maxWidth: '100%', aspectRatio: viewport.width / viewport.height }}
                onPointerDown={previewDown}
                onPointerMove={previewMove}
                onPointerUp={previewUp}
                onPointerCancel={previewUp}
              >
                <PdfPageCanvas
                  pdf={pdf}
                  pageNumber={page}
                  scale={420 / viewport.width}
                  className="pointer-events-none absolute inset-0 h-full! w-full!"
                />
                <div
                  data-move={editing ? 'true' : undefined}
                  className={`absolute border-2 ${editing ? 'cursor-move' : 'pointer-events-none'}`}
                  style={{
                    left: `${rect.x}%`,
                    top: `${rect.y}%`,
                    width: `${rect.w}%`,
                    height: `${rect.h}%`,
                    borderColor: color,
                    backgroundColor: color,
                    opacity: clamp(opacity, 5, 100) / 100 * 0.45,
                  }}
                >
                  {editing && <span data-resize="true" aria-hidden="true"
                    className="absolute -bottom-2 -right-2 size-5 cursor-nwse-resize rounded border border-ink bg-surface" />}
                </div>
              </div>
            ) : previewError ? (
              <Alert tone="danger">{t('error.documentError')}</Alert>
            ) : (
              <div className="flex h-40 items-center justify-center">
                <Spinner />
              </div>
            )}
          </div>
          <div className="grid grid-cols-2 gap-2 sm:grid-cols-4">
            {(['x', 'y', 'w', 'h'] as const).map((key) => (
              <Field key={key} label={`${key.toUpperCase()} %`}>
                <Input
                  type="number"
                  min={0}
                  max={100}
                  value={rect[key]}
                  onChange={(event) =>
                    setRect((current) => ({
                      ...current,
                      [key]: Number(event.target.value),
                    }))
                  }
                />
              </Field>
            ))}
          </div>
          <div className="grid gap-3 sm:grid-cols-2">
            <Field label={t('annotations.color')}>
              <Input type="color" value={color} onChange={(event) => setColor(event.target.value)} />
            </Field>
            <Field label={t('annotations.opacity')}>
              <Input
                type="number"
                min={5}
                max={100}
                value={opacity}
                onChange={(event) => setOpacity(Number(event.target.value))}
              />
            </Field>
          </div>
          {(kind === 'square' || kind === 'line') && (
            <Field label={t('annotations.borderWidth')}>
              <Input
                type="number"
                min={1}
                max={20}
                value={borderWidth}
                onChange={(event) => setBorderWidth(Number(event.target.value))}
              />
            </Field>
          )}
          <Field label={t('annotations.contents')}>
            <Textarea
              rows={3}
              value={contents}
              maxLength={4000}
              onChange={(event) => setContents(event.target.value)}
            />
          </Field>
          {(doc.analysis.signatures?.length ?? 0) > 0 && (
            <Checkbox
              checked={confirm}
              onChange={setConfirm}
              label={t('annotations.confirmSignature')}
            />
          )}
        </div>
      </Dialog>
    </div>
  );
}
