import { useEffect, useMemo, useRef, useState, type PointerEvent as ReactPointerEvent } from 'react';
import { Link, useNavigate, useParams, useSearchParams } from 'react-router-dom';
import {
  ArrowDown,
  ArrowLeft,
  ArrowUp,
  ChevronLeft,
  ChevronRight,
  FilePlus2,
  GripVertical,
  Search,
  Upload,
  X,
} from 'lucide-react';
import type { PDFDocumentProxy } from 'pdfjs-dist';
import { api, uploadDocuments } from '@/lib/api';
import { useAuth } from '@/lib/auth';
import { usePageMeta } from '@/lib/hooks';
import { useI18n, errorMessage } from '@/lib/i18n';
import { useToast } from '@/lib/toast';
import { openPdf } from '@/lib/pdf';
import type { Capabilities, Doc, DocumentListResponse, FormField, Job } from '@/lib/types';
import { toolByKind } from '@/lib/tools';
import {
  Alert,
  Button,
  Checkbox,
  Field,
  Input,
  Select,
  Spinner,
  Textarea,
} from '@/components/ui';
import { DocumentStatus, DocumentThumb } from '@/components/documents';
import { PdfPageCanvas, PdfPageThumb } from '@/components/pdf-page';
import { cn, formatBytes, isImageMime } from '@/lib/utils';

function normalizedPageSpec(pages: number[]): string {
  const sorted = [...new Set(pages)].sort((a, b) => a - b);
  const parts: string[] = [];
  let start = sorted[0];
  let previous = sorted[0];
  for (let index = 1; index <= sorted.length; index += 1) {
    const page = sorted[index];
    if (page === previous + 1) {
      previous = page;
      continue;
    }
    if (start !== undefined) parts.push(start === previous ? `${start}` : `${start}-${previous}`);
    start = page;
    previous = page;
  }
  return parts.join(',');
}

function PageSelectionPanel({
  doc,
  mode,
  selected,
  onSelectedChange,
  order,
  onOrderChange,
  angle,
  onAngleChange,
}: {
  doc: Doc;
  mode: 'select' | 'reorder' | 'rotate';
  selected: number[];
  onSelectedChange: (pages: number[]) => void;
  order?: number[];
  onOrderChange?: (order: number[]) => void;
  angle?: number;
  onAngleChange?: (angle: number) => void;
}) {
  const { t } = useI18n();
  const [pdf, setPdf] = useState<PDFDocumentProxy | null>(null);
  const [dragIndex, setDragIndex] = useState<number | null>(null);
  const [showAllPages, setShowAllPages] = useState(false);
  const pageCap = showAllPages ? doc.page_count || 0 : Math.min(200, doc.page_count || 0);
  const pages = useMemo(
    () => Array.from({ length: pageCap }, (_, i) => i + 1),
    [pageCap],
  );

  useEffect(() => {
    let active = true;
    const task = openPdf(doc.download_url);
    task.promise.then((document) => active && setPdf(document)).catch(() => undefined);
    return () => {
      active = false;
      void task.destroy();
    };
  }, [doc.download_url]);

  if (!pdf) {
    return (
      <div className="flex items-center gap-2 text-sm text-muted">
        <Spinner /> {t('common.loading')}
      </div>
    );
  }

  return (
    <div className="space-y-3">
      {mode === 'rotate' && (
        <Field label={t('tool.rotateAngle')}>
          <Select value={angle ?? 90} onChange={(event) => onAngleChange?.(Number(event.target.value))}>
            <option value={90}>90°</option>
            <option value={180}>180°</option>
            <option value={270}>270°</option>
          </Select>
        </Field>
      )}
      <div className="flex flex-wrap gap-2">
        <Button
          variant="outline"
          size="sm"
          onClick={() => onSelectedChange(Array.from({ length: doc.page_count || 0 }, (_, i) => i + 1))}
        >
          {t('common.all')}
        </Button>
        <Button variant="outline" size="sm" onClick={() => onSelectedChange([])}>
          {t('common.none')}
        </Button>
        <span className="self-center text-xs text-muted">
          {selected.length} / {doc.page_count}
        </span>
        {!showAllPages && (doc.page_count || 0) > 200 && (
          <Button variant="ghost" size="sm" onClick={() => setShowAllPages(true)}>
            {t('common.showAll', { count: doc.page_count })}
          </Button>
        )}
      </div>
      {mode === 'reorder' && order ? (
        <div className="grid max-h-96 grid-cols-3 gap-2 overflow-y-auto pr-1 sm:grid-cols-4">
          {order.map((pageNumber, index) => (
            <button
              key={pageNumber}
              type="button"
              draggable
              onDragStart={() => setDragIndex(index)}
              onDragOver={(event) => event.preventDefault()}
              onDrop={() => {
                if (dragIndex === null || !onOrderChange) return;
                const next = [...order];
                const [moved] = next.splice(dragIndex, 1);
                next.splice(index, 0, moved);
                onOrderChange(next);
                setDragIndex(null);
              }}
              className="group relative rounded-lg border border-line bg-surface p-1 text-[10px] hover:border-accent"
            >
              <PdfPageThumb pdf={pdf} pageNumber={pageNumber} />
              <span className="mt-1 flex items-center justify-center gap-1 text-muted">
                <GripVertical className="size-3" /> {index + 1}
              </span>
              <span className="absolute left-1 top-1 rounded bg-surface/90 px-1 font-mono text-[9px]">
                {pageNumber}
              </span>
            </button>
          ))}
        </div>
      ) : (
        <div className="grid max-h-96 grid-cols-3 gap-2 overflow-y-auto pr-1 sm:grid-cols-4">
          {pages.map((pageNumber) => {
            const isSelected = selected.includes(pageNumber);
            return (
              <button
                key={pageNumber}
                type="button"
                onClick={() =>
                  onSelectedChange(
                    isSelected
                      ? selected.filter((page) => page !== pageNumber)
                      : [...selected, pageNumber],
                  )
                }
                className={cn(
                  'rounded-lg border p-1 text-[10px]',
                  isSelected
                    ? 'border-accent bg-accent/5 text-accent'
                    : 'border-line bg-surface text-muted hover:border-accent/40',
                )}
                aria-pressed={isSelected}
              >
                <PdfPageThumb pdf={pdf} pageNumber={pageNumber} />
                <span className="mt-1 block">{pageNumber}</span>
              </button>
            );
          })}
        </div>
      )}
    </div>
  );
}

function RedactionPanel({
  doc,
  pages,
  onChange,
}: {
  doc: Doc;
  pages: Record<number, Array<{ x: number; y: number; w: number; h: number }>>;
  onChange: (pages: Record<number, Array<{ x: number; y: number; w: number; h: number }>>) => void;
}) {
  const { t } = useI18n();
  const [pdf, setPdf] = useState<PDFDocumentProxy | null>(null);
  const [pageNumber, setPageNumber] = useState(1);
  const [size, setSize] = useState({ width: 600, height: 800 });
  const [containerWidth, setContainerWidth] = useState(560);
  const [drawing, setDrawing] = useState<{ x: number; y: number } | null>(null);
  const [draft, setDraft] = useState<{ x: number; y: number; w: number; h: number } | null>(null);
  const overlayRef = useRef<HTMLDivElement>(null);
  const scrollWrapRef = useRef<HTMLDivElement>(null);

  useEffect(() => {
    const node = scrollWrapRef.current;
    if (!node) return;
    const update = (w: number) => setContainerWidth(Math.max(240, w - 20));
    update(node.getBoundingClientRect().width);
    const observer = new ResizeObserver((entries) => {
      const rect = entries[0]?.contentRect;
      if (rect) update(rect.width);
    });
    observer.observe(node);
    return () => observer.disconnect();
  }, [pdf]);

  useEffect(() => {
    let active = true;
    const task = openPdf(doc.download_url);
    task.promise.then((document) => active && setPdf(document)).catch(() => undefined);
    return () => {
      active = false;
      void task.destroy();
    };
  }, [doc.download_url]);

  const rects = pages[pageNumber] ?? [];

  const point = (event: ReactPointerEvent) => {
    const rect = overlayRef.current?.getBoundingClientRect();
    if (!rect) return { x: 0, y: 0 };
    return {
      x: Math.min(1, Math.max(0, (event.clientX - rect.left) / rect.width)),
      y: Math.min(1, Math.max(0, (event.clientY - rect.top) / rect.height)),
    };
  };

  const commitDraft = () => {
    if (!draft || draft.w < 0.005 || draft.h < 0.005) {
      setDraft(null);
      return;
    }
    onChange({ ...pages, [pageNumber]: [...rects, draft] });
    setDraft(null);
  };

  if (!pdf) {
    return (
      <div className="flex items-center gap-2 text-sm text-muted">
        <Spinner /> {t('common.loading')}
      </div>
    );
  }

  return (
    <div className="space-y-3">
      <div className="flex items-center gap-2">
        <Button
          variant="outline"
          size="icon"
          onClick={() => setPageNumber((value) => Math.max(1, value - 1))}
          disabled={pageNumber <= 1}
          aria-label={t('viewer.previousPage')}
        >
          <ChevronLeft className="size-4" />
        </Button>
        <span className="text-xs">
          {t('common.page')} {pageNumber} / {doc.page_count}
        </span>
        <Button
          variant="outline"
          size="icon"
          onClick={() => setPageNumber((value) => Math.min(doc.page_count, value + 1))}
          disabled={pageNumber >= doc.page_count}
          aria-label={t('viewer.nextPage')}
        >
          <ChevronRight className="size-4" />
        </Button>
        <div className="ml-auto flex items-center gap-2 text-xs text-muted">
          {Object.values(pages).reduce((total, list) => total + list.length, 0)} areas
          <Button
            variant="ghost"
            size="sm"
            onClick={() => {
              onChange({});
              setDraft(null);
            }}
          >
            {t('tool.clearAreas')}
          </Button>
        </div>
      </div>
      <div ref={scrollWrapRef} className="overflow-auto rounded-lg border border-line bg-surface-2 p-2">
        <div
          ref={overlayRef}
          className="relative mx-auto max-w-full cursor-crosshair touch-none bg-white shadow"
          style={{
            width: Math.min(size.width, containerWidth),
            aspectRatio: `${Math.max(1, size.width)} / ${Math.max(1, size.height)}`,
          }}
          onPointerDown={(event) => {
            if (event.target !== event.currentTarget) return;
            const p = point(event);
            setDrawing(p);
            setDraft({ x: p.x, y: p.y, w: 0.001, h: 0.001 });
            event.currentTarget.setPointerCapture(event.pointerId);
          }}
          onPointerMove={(event) => {
            if (!drawing) return;
            const p = point(event);
            setDraft({
              x: Math.min(drawing.x, p.x),
              y: Math.min(drawing.y, p.y),
              w: Math.abs(p.x - drawing.x),
              h: Math.abs(p.y - drawing.y),
            });
          }}
          onPointerUp={() => {
            setDrawing(null);
            commitDraft();
          }}
        >
          <div className="pointer-events-none size-full [&_canvas]:!h-full [&_canvas]:!w-full">
            <PdfPageCanvas
              pdf={pdf}
              pageNumber={pageNumber}
              scale={1}
              onSize={(next) =>
                setSize((current) =>
                  current.width === next.width && current.height === next.height
                    ? current
                    : next,
                )
              }
            />
          </div>
          {rects.map((rect, index) => (
            <div
              key={index}
              className="absolute border border-danger/60 bg-black/80"
              style={{
                left: `${rect.x * 100}%`,
                top: `${rect.y * 100}%`,
                width: `${rect.w * 100}%`,
                height: `${rect.h * 100}%`,
              }}
            >
              <button
                type="button"
                onClick={(event) => {
                  event.stopPropagation();
                  onChange({
                    ...pages,
                    [pageNumber]: rects.filter((_, i) => i !== index),
                  });
                }}
                className="absolute -right-2 -top-2 rounded-full bg-danger p-0.5 text-white"
                aria-label={t('common.remove')}
              >
                <X className="size-3" />
              </button>
            </div>
          ))}
          {draft && (
            <div
              className="absolute border-2 border-danger bg-black/60"
              style={{
                left: `${draft.x * 100}%`,
                top: `${draft.y * 100}%`,
                width: `${draft.w * 100}%`,
                height: `${draft.h * 100}%`,
              }}
            />
          )}
        </div>
      </div>
      <p className="text-xs leading-relaxed text-muted">{t('tool.redactionHint')}</p>
    </div>
  );
}

export function ToolRunnerPage() {
  const { kind = '' } = useParams();
  const [searchParams] = useSearchParams();
  const navigate = useNavigate();
  const { t, language } = useI18n();
  const toast = useToast();
  const { refresh: refreshAuth } = useAuth();
  const tool = toolByKind(kind);
  const [capabilities, setCapabilities] = useState<Capabilities | null>(null);
  const [documents, setDocuments] = useState<Doc[]>([]);
  const [loading, setLoading] = useState(true);
  const [query, setQuery] = useState('');
  const [selectedIds, setSelectedIds] = useState<string[]>([]);
  const [options, setOptions] = useState<Record<string, unknown>>({});
  const [temporary, setTemporary] = useState(false);
  const [confirmSignatures, setConfirmSignatures] = useState(false);
  const [password, setPassword] = useState('');
  const [passwordConfirm, setPasswordConfirm] = useState('');
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState('');
  const [pageSelection, setPageSelection] = useState<number[]>([]);
  const [pageOrder, setPageOrder] = useState<number[]>([]);
  const [rotateAngle, setRotateAngle] = useState(90);
  const [redactions, setRedactions] = useState<Record<number, Array<{ x: number; y: number; w: number; h: number }>>>({});
  const [formValues, setFormValues] = useState<Record<string, string | string[]>>({});
  const [formFields, setFormFields] = useState<FormField[]>([]);
  const [uploading, setUploading] = useState(false);
  const [piiPatterns, setPiiPatterns] = useState<string[]>(['email', 'iban', 'cnp', 'card', 'phone']);
  const [piiSearching, setPiiSearching] = useState(false);
  const [piiMatches, setPiiMatches] = useState<Array<{ page: number; label: string; match: string; x: number; y: number; w: number; h: number }>>([]);
  const [piiSelected, setPiiSelected] = useState<Set<number>>(new Set());
  const uploadRef = useRef<HTMLInputElement>(null);
  usePageMeta({ title: `${tool ? t(tool.titleKey) : 'Tool'} — DocForge`, noindex: true });

  const loadDocuments = async () => {
    try {
      const response = await api<DocumentListResponse>('/documents?limit=200&sort=name_asc');
      setDocuments(response.documents);
      return response.documents;
    } catch (reason) {
      setError(errorMessage(t, reason));
      return [];
    } finally {
      setLoading(false);
    }
  };

  useEffect(() => {
    void api<Capabilities>('/capabilities').then(setCapabilities).catch(() => undefined);
    void loadDocuments();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  useEffect(() => {
    const requested = searchParams.get('doc');
    if (requested) setSelectedIds([requested]);
  }, [searchParams]);

  const selectedDocs = useMemo(
    () => selectedIds.map((id) => documents.find((doc) => doc.id === id)).filter(Boolean) as Doc[],
    [selectedIds, documents],
  );
  const primary = selectedDocs[0];

  useEffect(() => {
    setConfirmSignatures(false);
  }, [selectedIds.join(',')]);

  useEffect(() => {
    if (!primary) {
      setFormFields([]);
      return;
    }
    if (kind === 'metadata_edit') {
      const meta = (primary.analysis?.metadata ?? {}) as Record<string, unknown>;
      setOptions((current) => ({
        ...current,
        title: current.title ?? String(meta.title ?? meta.Title ?? ''),
        author: current.author ?? String(meta.author ?? meta.Author ?? ''),
        subject: current.subject ?? String(meta.subject ?? meta.Subject ?? ''),
        keywords: current.keywords ?? String(meta.keywords ?? meta.Keywords ?? ''),
        creator: current.creator ?? String(meta.creator ?? meta.Creator ?? ''),
        producer: current.producer ?? String(meta.producer ?? meta.Producer ?? ''),
      }));
    }
    if (kind === 'fill_forms') {
      api<{ form_fields: FormField[] }>(`/documents/${primary.id}/metadata`)
        .then((response) => {
          setFormFields(response.form_fields ?? []);
          const initial: Record<string, string | string[]> = {};
          for (const field of response.form_fields ?? [])
            initial[field.name] = field.multi_select
              ? field.selected_values ?? []
              : field.selected_values?.[0] ?? field.value ?? '';
          setFormValues(initial);
        })
        .catch(() => setFormFields([]));
    }
  }, [primary, kind]);

  const filtered = useMemo(() => {
    const needle = query.trim().toLowerCase();
    return documents.filter((doc) => {
      if (doc.status !== 'ready' &&
          !(tool?.kind === 'repair_pdf' && doc.status === 'error' && doc.mime === 'application/pdf')) return false;
      if (needle && !doc.name.toLowerCase().includes(needle)) return false;
      if (!tool) return true;
      if (tool.input === 'pdf') return doc.mime === 'application/pdf';
      if (tool.input === 'images') return isImageMime(doc.mime);
      if (tool.input === 'office')
        return (
          doc.mime.includes('word') ||
          doc.mime.includes('spreadsheet') ||
          doc.mime.includes('presentation') ||
          doc.mime.includes('opendocument') ||
          doc.mime === 'text/plain' ||
          doc.mime === 'application/rtf'
        );
      return true;
    });
  }, [documents, query, tool]);

  useEffect(() => {
    if (primary?.page_count) {
      setPageOrder(Array.from({ length: primary.page_count }, (_, index) => index + 1));
      if (kind === 'rotate_pages')
        setPageSelection(Array.from({ length: primary.page_count }, (_, index) => index + 1));
      else
        setPageSelection([]);
    }
  }, [primary, kind]);

  useEffect(() => {
    if (kind === 'editor_export' && primary) {
      navigate(`/app/documents/${primary.id}/edit`);
    }
  }, [kind, primary, navigate]);

  if (!tool) {
    return <Alert tone="danger">{t('tools.notAvailable')}</Alert>;
  }

  const unavailable =
    (tool.feature && capabilities && capabilities.features?.[tool.feature] === false) ||
    (tool.kind === 'ocr' && capabilities && !capabilities.tools?.tesseract) ||
    (tool.kind === 'office_to_pdf' && capabilities && !capabilities.tools?.libreoffice);

  const signed = selectedDocs.some((doc) => (doc.analysis.signatures?.length ?? 0) > 0);
  const signatureUnknown = tool.kind === 'repair_pdf' &&
    selectedDocs.some((doc) => doc.status === 'error');
  const needsSignatureConfirmation = signed || signatureUnknown;

  const toggle = (id: string) => {
    setSelectedIds((current) => {
      if (current.includes(id)) return current.filter((value) => value !== id);
      if (current.length >= tool.maxInputs) return [...current.slice(1), id];
      return [...current, id];
    });
  };

  const runPiiSearch = async () => {
    if (!primary) return;
    setPiiSearching(true);
    setError('');
    setPiiMatches([]);
    setPiiSelected(new Set());
    try {
      const terms = options.terms
        ? String(options.terms).split(',').map((item) => item.trim()).filter(Boolean)
        : [];
      const created = await api<{ job: Job }>('/jobs', {
        method: 'POST',
        json: {
          kind: 'redact_search',
          document_ids: [primary.id],
          params: { patterns: piiPatterns, terms },
          temporary: true,
        },
      });
      let finished: Job | null = null;
      for (let attempt = 0; attempt < 45; attempt += 1) {
        await new Promise((resolve) => window.setTimeout(resolve, 1000));
        const polled = await api<{ job: Job }>(`/jobs/${created.job.id}`);
        if (['succeeded', 'failed', 'canceled'].includes(polled.job.status)) {
          finished = polled.job;
          break;
        }
      }
      if (!finished) {
        setError('PII search is still running; check Jobs for results.');
        return;
      }
      if (finished.status !== 'succeeded') {
        setError(finished.error || 'PII search failed.');
        return;
      }
      const rawMatches = Array.isArray((finished.result as { matches?: unknown[] })?.matches)
        ? ((finished.result as { matches: typeof piiMatches }).matches)
        : [];
      setPiiMatches(rawMatches);
      setPiiSelected(new Set(rawMatches.map((_, idx) => idx)));
      if (rawMatches.length === 0) toast.info('No sensitive data matches found.');
      else toast.success(`Found ${rawMatches.length} potential matches.`);
    } catch (reason) {
      setError(errorMessage(t, reason));
    } finally {
      setPiiSearching(false);
    }
  };

  const applyPiiMatches = () => {
    const next: Record<number, Array<{ x: number; y: number; w: number; h: number }>> = { ...redactions };
    for (const [idx, match] of piiMatches.entries()) {
      if (!piiSelected.has(idx)) continue;
      const list = [...(next[match.page] ?? [])];
      list.push({ x: match.x, y: match.y, w: match.w, h: match.h });
      next[match.page] = list;
    }
    setRedactions(next);
    toast.success(`Added ${piiSelected.size} redaction boxes.`);
  };

  const upload = async (files: FileList | File[]) => {
    setUploading(true);
    try {
      const result = await uploadDocuments(Array.from(files), { temporary });
      const fresh = await loadDocuments();
      const newIds = result.documents.map((doc) => doc.id);
      const ready = fresh.filter((doc) => newIds.includes(doc.id) && doc.status === 'ready');
      if (ready.length > 0) setSelectedIds(ready.slice(0, tool.maxInputs).map((doc) => doc.id));
      toast.success(t('library.uploaded'));
      void refreshAuth();
    } catch (reason) {
      toast.error(t('library.uploadFailed'), errorMessage(t, reason));
    } finally {
      setUploading(false);
    }
  };

  const run = async () => {
    if (!primary) {
      setError(t('tool.selectAtLeastOne'));
      return;
    }
    if (selectedDocs.length < tool.minInputs) {
      setError(t('tool.invalidSelection'));
      return;
    }
    if (tool.kind === 'images_to_pdf' && selectedDocs.some((doc) => !isImageMime(doc.mime))) {
      setError(t('tool.imagesOnly'));
      return;
    }
    if (needsSignatureConfirmation && !confirmSignatures) {
      setError(t('error.signatureConfirmationRequired'));
      return;
    }
    if ((tool.kind === 'encrypt' || tool.kind === 'decrypt') && !password) {
      setError(t('error.passwordRequired'));
      return;
    }
    if (tool.kind === 'encrypt' && password !== passwordConfirm) {
      setError(t('error.passwordMismatch'));
      return;
    }
    setBusy(true);
    setError('');
    try {
      const params: Record<string, unknown> = { ...options, temporary };
      if (needsSignatureConfirmation) params.confirm_signatures = confirmSignatures;
      if (
        ['extract_pages', 'remove_pages', 'rotate_pages'].includes(tool.kind)
      ) {
        if (pageSelection.length === 0) {
          setError(t('tool.invalidSelection'));
          setBusy(false);
          return;
        }
        if (tool.kind === 'rotate_pages') {
          params.rotations = [
            { pages: normalizedPageSpec(pageSelection), angle: rotateAngle },
          ];
        } else {
          params.pages = normalizedPageSpec(pageSelection);
        }
      }
      if (tool.kind === 'reorder_pages') {
        params.order = pageOrder;
      }
      if (tool.kind === 'redact') {
        const pageList = Object.entries(redactions)
          .filter(([, rects]) => rects.length > 0)
          .map(([page, rects]) => ({ page: Number(page), rects }));
        if (pageList.length === 0) {
          setError(t('tool.addRedaction'));
          setBusy(false);
          return;
        }
        params.pages = pageList;
        params.sanitize = true;
        if (options.terms) params.terms = String(options.terms).split(',').map((term) => term.trim()).filter(Boolean);
      }
      if (tool.kind === 'fill_forms') {
        const values = Object.fromEntries(
          formFields
            .filter((field) => !field.read_only && field.type !== 'signature' && field.type !== 'button')
            .map((field) => [field.name, formValues[field.name] ?? '']),
        );
        if (Object.keys(values).length === 0) {
          setError(t('tool.formNoFields'));
          setBusy(false);
          return;
        }
        params.values = values;
      }
      if (tool.kind === 'metadata_edit') {
        params.metadata = {
          title: options.title ?? '',
          author: options.author ?? '',
          subject: options.subject ?? '',
          keywords: options.keywords ?? '',
          creator: options.creator ?? '',
          producer: options.producer ?? '',
        };
      }
      if (tool.kind === 'watermark') {
        params.text = options.text || 'CONFIDENTIAL';
        params.opacity = Number(options.opacity ?? 18);
        params.rotation = Number(options.rotation ?? 45);
        params.fontSize = Number(options.fontSize ?? 58);
        params.color = options.color || '#6b7280';
        params.tiled = Boolean(options.tiled ?? false);
        params.underlay = Boolean(options.underlay ?? false);
        if (options.target_pages) params.target_pages = String(options.target_pages).trim();
        params.skip_first = Boolean(options.skip_first ?? false);
      }
      if (tool.kind === 'page_numbers') {
        params.text = options.text || 'Page {n} of {total}';
        params.position = options.position || 'bottom-center';
        params.fontSize = Number(options.fontSize ?? 10);
        params.start = Number(options.start ?? 1);
        params.color = options.color || '#374151';
        params.skip_first = Boolean(options.skip_first ?? false);
        params.mirror_even = Boolean(options.mirror_even ?? false);
        if (options.target_pages) params.target_pages = String(options.target_pages).trim();
      }
      if (tool.kind === 'split_bookmarks') {
        params.level = Number(options.level ?? 1);
        params.max_parts = Number(options.max_parts ?? 50);
      }
      if (tool.kind === 'split_size') {
        params.max_mb = Number(options.max_mb ?? 5);
      }
      if (tool.kind === 'scan_cleanup') {
        params.mode = options.mode ?? 'grayscale';
        params.dpi = Number(options.dpi ?? 200);
        params.autocontrast = Boolean(options.autocontrast ?? true);
        params.auto_crop = Boolean(options.auto_crop ?? false);
        params.deskew = Boolean(options.deskew ?? true);
        params.ocr = Boolean(options.ocr ?? false);
        params.language = options.language ?? 'ron+eng';
      }
      if (tool.kind === 'split') {
        if (options.mode === 'ranges') {
          const ranges = String(options.ranges ?? '')
            .split('\n')
            .map((line) => line.trim())
            .filter(Boolean)
            .map((line, index) => {
              const [pages, ...nameParts] = line.split('|');
              return { pages: pages?.trim(), name: nameParts.join('|').trim() || `part-${index + 1}` };
            });
          if (ranges.length === 0) {
            setError(t('tool.rangesHint'));
            setBusy(false);
            return;
          }
          params.ranges = ranges;
        } else {
          params.mode = options.mode ?? 'each_page';
          params.chunk_size = Number(options.chunk_size ?? 10);
        }
      }
      if (tool.kind === 'compress') {
        params.preset = options.preset ?? 'balanced';
        params.dpi = Number(options.dpi ?? 150);
        params.quality = Number(options.quality ?? 80);
        if (options.target_mb) params.target_bytes = Math.round(Number(options.target_mb) * 1024 * 1024);
        if (options.target_total_mb)
          params.target_total_bytes = Math.round(Number(options.target_total_mb) * 1024 * 1024);
      }
      if (tool.kind === 'ocr') {
        params.language = options.language ?? 'ron+eng';
        params.mode = options.mode ?? 'skip';
        params.deskew = Boolean(options.deskew ?? true);
        params.rotate_pages = Boolean(options.rotate_pages ?? true);
      }
      if (tool.kind === 'pdf_to_images') {
        params.pages = options.pages || '1-z';
        params.format = options.format ?? 'png';
        params.dpi = Number(options.dpi ?? 150);
      }
      if (tool.kind === 'images_to_pdf') {
        params.page_size = options.page_size ?? 'auto';
        params.margin_mm = Number(options.margin_mm ?? 0);
        params.name = options.name || 'images.pdf';
      }
      if (tool.kind === 'insert_blank') {
        params.after_page = Number(options.after_page ?? primary.page_count);
        params.count = Number(options.count ?? 1);
      }
      if (tool.kind === 'sanitize') {
        params.remove_forms = Boolean(options.remove_forms ?? true);
        params.remove_annotations = Boolean(options.remove_annotations ?? false);
      }
      if (tool.kind === 'encrypt') {
        params.allow_print = Boolean(options.allow_print ?? true);
        params.allow_copy = Boolean(options.allow_copy ?? false);
      }
      if (tool.kind === 'nup' || tool.kind === 'booklet') {
        params.page_size = options.page_size ?? 'a4';
        params.landscape = Boolean(options.landscape ?? true);
        params.margin_mm = Number(options.margin_mm ?? 8);
        params.gap_mm = Number(options.gap_mm ?? 6);
        if (tool.kind === 'nup') {
          params.cols = Number(options.cols ?? 2);
          params.rows = Number(options.rows ?? 2);
        }
      }
      if (tool.kind === 'crop_pages') {
        params.margin_mm = Number(options.margin_mm ?? 10);
        params.pages = options.pages ?? '1-z';
      }
      if (tool.kind === 'merge' && options.name) params.name = options.name;
      if (tool.kind === 'pdf_to_text') {
        params.confirm_signatures = confirmSignatures;
      }

      const response = await api<{ job: Job }>('/jobs', {
        method: 'POST',
        json: {
          kind: tool.kind,
          document_ids: selectedIds,
          params,
          temporary,
          password: password || undefined,
          confirm_signatures: confirmSignatures,
        },
      });
      toast.success(t('tool.jobStarted'));
      navigate(`/app/jobs/${response.job.id}`);
    } catch (reason) {
      setError(errorMessage(t, reason));
    } finally {
      setBusy(false);
    }
  };

  const needsPagePanel = ['extract_pages', 'remove_pages', 'reorder_pages', 'rotate_pages'].includes(tool.kind);

  return (
    <div className="space-y-5">
      <div>
        <Link
          to="/app/tools"
          className="inline-flex items-center gap-1.5 text-xs text-muted hover:text-ink"
        >
          <ArrowLeft className="size-3.5" /> {t('nav.tools')}
        </Link>
        <div className="mt-2 flex items-start gap-3">
          <span className="flex size-11 shrink-0 items-center justify-center rounded-xl bg-accent/10 text-accent">
            <tool.icon className="size-5" />
          </span>
          <div>
            <h1 className="font-serif text-2xl font-semibold tracking-tight">{t(tool.titleKey)}</h1>
            <p className="mt-1 max-w-2xl text-sm leading-relaxed text-muted">
              {t(tool.descriptionKey)}
            </p>
          </div>
        </div>
      </div>

      {unavailable && <Alert tone="warning">{t('tools.notAvailable')}</Alert>}
      {error && <Alert tone="danger">{error}</Alert>}
      {needsSignatureConfirmation && (
        <Alert tone="warning" title={t(signatureUnknown ? 'tools.repairSignatureWarning' : 'tools.signatureWarning')}>
          <label className="mt-2 flex items-center gap-2 text-sm">
            <input
              type="checkbox"
              checked={confirmSignatures}
              onChange={(event) => setConfirmSignatures(event.target.checked)}
              className="size-4 accent-[var(--accent)]"
            />
            {t('tools.confirmSignatures')}
          </label>
        </Alert>
      )}

      <div className="grid gap-5 lg:grid-cols-[1.1fr_0.9fr]">
        <section className="rounded-xl border border-line bg-surface p-4">
          <div className="flex flex-wrap items-center justify-between gap-2">
            <h2 className="font-serif text-lg font-semibold">{t('tools.inputs')}</h2>
            <div className="flex gap-2">
              <Button
                variant="outline"
                size="sm"
                onClick={() => uploadRef.current?.click()}
                loading={uploading}
              >
                <Upload className="size-3.5" /> {t('common.upload')}
              </Button>
              <input
                ref={uploadRef}
                type="file"
                multiple
                className="hidden"
                accept={
                  tool.input === 'images'
                    ? 'image/png,image/jpeg,image/webp,image/tiff'
                    : tool.input === 'pdf'
                      ? '.pdf,application/pdf'
                      : tool.input === 'office'
                        ? '.doc,.docx,.xls,.xlsx,.ppt,.pptx,.odt,.ods,.odp,.txt,.rtf'
                        : '.pdf,.png,.jpg,.jpeg,.tif,.tiff,.webp,.doc,.docx,.xls,.xlsx,.ppt,.pptx,.odt,.ods,.odp,.txt,.rtf'
                }
                onChange={(event) => {
                  if (event.target.files?.length) void upload(event.target.files);
                  event.target.value = '';
                }}
              />
            </div>
          </div>
          <div className="relative mt-3">
            <Search className="pointer-events-none absolute left-3 top-1/2 size-4 -translate-y-1/2 text-muted" />
            <Input
              value={query}
              onChange={(event) => setQuery(event.target.value)}
              placeholder={t('library.searchPlaceholder')}
              className="pl-9"
            />
          </div>
          <p className="mt-2 text-[11px] text-muted">
            {tool.minInputs === tool.maxInputs
              ? `${t('tools.selectDocuments')}: ${tool.maxInputs}`
              : `${t('tools.selectDocuments')}: ${tool.minInputs}–${tool.maxInputs}`}
          </p>
          {loading ? (
            <div className="flex justify-center py-10">
              <Spinner />
            </div>
          ) : filtered.length === 0 ? (
            <p className="mt-4 rounded-lg border border-dashed border-line p-6 text-center text-sm text-muted">
              {t('tools.noDocuments')}
            </p>
          ) : (
            <ul className="mt-3 max-h-80 divide-y divide-line overflow-y-auto rounded-lg border border-line">
              {filtered.map((doc) => {
                const active = selectedIds.includes(doc.id);
                return (
                  <li key={doc.id}>
                    <button
                      type="button"
                      onClick={() => toggle(doc.id)}
                      className={cn(
                        'flex w-full items-center gap-3 px-3 py-2 text-left hover:bg-surface-2/60',
                        active && 'bg-accent/5',
                      )}
                    >
                      <span
                        className={cn(
                          'flex size-5 shrink-0 items-center justify-center rounded border',
                          active ? 'border-accent bg-accent text-accent-contrast' : 'border-line',
                        )}
                      >
                        {active && <span className="text-[10px]">✓</span>}
                      </span>
                      <DocumentThumb doc={doc} className="h-10 w-8 shrink-0 rounded border border-line" />
                      <span className="min-w-0 flex-1">
                        <span className="block truncate text-sm">{doc.name}</span>
                        <span className="mt-0.5 flex items-center gap-1.5 text-[10px] text-muted">
                          {doc.page_count > 0 ? `${doc.page_count}p · ` : ''}
                          {formatBytes(doc.size_bytes, language)}
                          <DocumentStatus doc={doc} />
                        </span>
                      </span>
                    </button>
                  </li>
                );
              })}
            </ul>
          )}
          <p className="mt-3 flex items-center gap-1.5 text-[11px] text-muted">
            <FilePlus2 className="size-3.5" /> {t('tools.uploadFirst')}
          </p>
        </section>

        <section className="space-y-4">
          <div className="rounded-xl border border-line bg-surface p-4">
            <h2 className="font-serif text-lg font-semibold">{t('tools.options')}</h2>
            <div className="mt-3 space-y-3">
              {needsPagePanel && primary && (
                <PageSelectionPanel
                  doc={primary}
                  mode={tool.kind === 'reorder_pages' ? 'reorder' : tool.kind === 'rotate_pages' ? 'rotate' : 'select'}
                  selected={pageSelection}
                  onSelectedChange={setPageSelection}
                  order={pageOrder}
                  onOrderChange={setPageOrder}
                  angle={rotateAngle}
                  onAngleChange={setRotateAngle}
                />
              )}
              {tool.kind === 'merge' && (
                <>
                  <Field label={t('tools.outputName')}>
                    <Input
                      value={String(options.name ?? '')}
                      onChange={(event) => setOptions({ ...options, name: event.target.value })}
                      placeholder="merged.pdf"
                    />
                  </Field>
                  {selectedDocs.length > 1 && (
                    <div className="space-y-1.5">
                      <p className="text-xs font-medium text-muted">{t('common.order')}</p>
                      <ul className="divide-y divide-line rounded-lg border border-line">
                        {selectedDocs.map((doc, index) => (
                          <li key={doc.id} className="flex items-center gap-2 px-2.5 py-1.5 text-xs">
                            <span className="w-5 font-mono text-muted">{index + 1}.</span>
                            <span className="min-w-0 flex-1 truncate">{doc.name}</span>
                            <Button
                              variant="ghost"
                              size="icon"
                              className="size-7"
                              disabled={index === 0}
                              aria-label={t('common.moveUp')}
                              onClick={() =>
                                setSelectedIds((current) => {
                                  const next = [...current];
                                  [next[index - 1], next[index]] = [next[index], next[index - 1]];
                                  return next;
                                })
                              }
                            >
                              <ArrowUp className="size-3.5" />
                            </Button>
                            <Button
                              variant="ghost"
                              size="icon"
                              className="size-7"
                              disabled={index === selectedDocs.length - 1}
                              aria-label={t('common.moveDown')}
                              onClick={() =>
                                setSelectedIds((current) => {
                                  const next = [...current];
                                  [next[index + 1], next[index]] = [next[index], next[index + 1]];
                                  return next;
                                })
                              }
                            >
                              <ArrowDown className="size-3.5" />
                            </Button>
                          </li>
                        ))}
                      </ul>
                    </div>
                  )}
                </>
              )}
              {tool.kind === 'split' && (
                <>
                  <Field label={t('tool.splitMode')}>
                    <Select
                      value={String(options.mode ?? 'each_page')}
                      onChange={(event) => setOptions({ ...options, mode: event.target.value })}
                    >
                      <option value="each_page">{t('tool.splitEach')}</option>
                      <option value="chunks">{t('tool.splitChunks')}</option>
                      <option value="ranges">{t('tool.splitRanges')}</option>
                    </Select>
                  </Field>
                  {options.mode === 'ranges' ? (
                    <Field label={t('tool.ranges')} hint={t('tool.rangesHint')}>
                      <Textarea
                        value={String(options.ranges ?? '')}
                        onChange={(event) => setOptions({ ...options, ranges: event.target.value })}
                        placeholder="1-3|intro\n4-6|body"
                        rows={4}
                      />
                    </Field>
                  ) : (
                    <Field label={t('tool.chunkSize')}>
                      <Input
                        type="number"
                        min={1}
                        max={500}
                        value={Number(options.chunk_size ?? 10)}
                        onChange={(event) =>
                          setOptions({ ...options, chunk_size: Number(event.target.value) })
                        }
                      />
                    </Field>
                  )}
                </>
              )}
              {tool.kind === 'compress' && (
                <>
                  <Field label={t('tool.preset')}>
                    <Select
                      value={String(options.preset ?? 'balanced')}
                      onChange={(event) => setOptions({ ...options, preset: event.target.value })}
                    >
                      <option value="lossless">{t('tool.presetLossless')}</option>
                      <option value="balanced">{t('tool.presetBalanced')}</option>
                      <option value="high">{t('tool.presetHigh')}</option>
                      <option value="custom">{t('tool.presetCustom')}</option>
                    </Select>
                  </Field>
                  {(options.preset === 'custom' || !options.preset) && (
                    <div className="grid grid-cols-2 gap-2">
                      <Field label={t('tool.dpi')}>
                        <Input
                          type="number"
                          min={72}
                          max={300}
                          value={Number(options.dpi ?? 150)}
                          onChange={(event) =>
                            setOptions({ ...options, dpi: Number(event.target.value) })
                          }
                        />
                      </Field>
                      <Field label={t('tool.quality')}>
                        <Input
                          type="number"
                          min={30}
                          max={95}
                          value={Number(options.quality ?? 80)}
                          onChange={(event) =>
                            setOptions({ ...options, quality: Number(event.target.value) })
                          }
                        />
                      </Field>
                    </div>
                  )}
                  <Field label={t('tool.compressTarget')} hint={t('tool.compressTargetHint')}>
                    <Input
                      type="number"
                      min={0}
                      step={0.1}
                      value={String(options.target_mb ?? '')}
                      onChange={(event) => setOptions({ ...options, target_mb: event.target.value })}
                      placeholder="e.g. 5"
                    />
                  </Field>
                  {selectedIds.length > 1 && (
                    <Field label={t('tool.combinedTarget')}>
                      <Input
                        type="number"
                        min={0}
                        step={0.1}
                        value={String(options.target_total_mb ?? '')}
                        onChange={(event) =>
                          setOptions({ ...options, target_total_mb: event.target.value })
                        }
                        placeholder="e.g. 10"
                      />
                    </Field>
                  )}
                </>
              )}
              {tool.kind === 'ocr' && (
                <>
                  <Field label={t('tool.language')}>
                    <Select
                      value={String(options.language ?? 'ron+eng')}
                      onChange={(event) => setOptions({ ...options, language: event.target.value })}
                    >
                      <option value="ron+eng">Română + English</option>
                      <option value="ron">Română</option>
                      <option value="eng">English</option>
                    </Select>
                  </Field>
                  <Field label={t('tool.ocrMode')}>
                    <Select
                      value={String(options.mode ?? 'skip')}
                      onChange={(event) => setOptions({ ...options, mode: event.target.value })}
                    >
                      <option value="skip">{t('tool.ocrSkip')}</option>
                      <option value="redo">{t('tool.ocrRedo')}</option>
                      <option value="force">{t('tool.ocrForce')}</option>
                    </Select>
                  </Field>
                  <Checkbox
                    checked={Boolean(options.deskew ?? true)}
                    onChange={(checked) => setOptions({ ...options, deskew: checked })}
                    label={t('tool.deskew')}
                  />
                  <Checkbox
                    checked={Boolean(options.rotate_pages ?? true)}
                    onChange={(checked) => setOptions({ ...options, rotate_pages: checked })}
                    label={t('tool.rotatePages')}
                  />
                  <Field label={t('tool.pages')} hint={t('tool.pagesHint')}>
                    <Input
                      value={String(options.pages ?? '')}
                      placeholder="1-z"
                      onChange={(event) => setOptions({ ...options, pages: event.target.value })}
                    />
                  </Field>
                  <Checkbox
                    checked={Boolean(options.export_text ?? false)}
                    onChange={(checked) => setOptions({ ...options, export_text: checked })}
                    label={t('tool.exportText')}
                  />
                </>
              )}
              {tool.kind === 'images_to_pdf' && (
                <>
                  <Field label={t('tool.pageSize')}>
                    <Select
                      value={String(options.page_size ?? 'auto')}
                      onChange={(event) => setOptions({ ...options, page_size: event.target.value })}
                    >
                      <option value="auto">{t('tool.auto')}</option>
                      <option value="a4">A4</option>
                      <option value="a3">A3</option>
                      <option value="letter">Letter</option>
                      <option value="legal">Legal</option>
                    </Select>
                  </Field>
                  <Field label={t('tool.margin')}>
                    <Input
                      type="number"
                      min={0}
                      max={50}
                      value={Number(options.margin_mm ?? 0)}
                      onChange={(event) =>
                        setOptions({ ...options, margin_mm: Number(event.target.value) })
                      }
                    />
                  </Field>
                </>
              )}
              {tool.kind === 'pdfa' && (
                <>
                  <Field label={t('tool.pdfaProfile')}>
                    <Select
                      value={String(options.profile ?? '2b')}
                      onChange={(event) => setOptions({ ...options, profile: event.target.value })}
                    >
                      <option value="2b">PDF/A-2b</option>
                      <option value="1b">PDF/A-1b</option>
                      <option value="3b">PDF/A-3b</option>
                    </Select>
                  </Field>
                  <Alert tone="info">{t('tool.pdfaHint')}</Alert>
                </>
              )}
              {tool.kind === 'pdf_to_docx' && (
                <>
                  <Field label={t('tool.docxMode')} hint={t('tool.docxTextHint')}>
                    <Select
                      value={String(options.mode ?? 'text')}
                      onChange={(event) => setOptions({ ...options, mode: event.target.value })}
                    >
                      <option value="text">{t('tool.docxTextMode')}</option>
                      <option value="layout">{t('tool.docxLayoutMode')}</option>
                      <option value="ocr">{t('tool.docxOcrMode')}</option>
                    </Select>
                  </Field>
                  <Field label={t('tool.pages')} hint={t('tool.pagesHint')}>
                    <Input
                      value={String(options.pages ?? '')}
                      placeholder="1-z"
                      onChange={(event) => setOptions({ ...options, pages: event.target.value })}
                    />
                  </Field>
                  {String(options.mode ?? 'text') === 'layout' && (
                    <Alert tone="warning">{t('tool.docxLayoutHint')}</Alert>
                  )}
                </>
              )}
              {tool.kind === 'extract_tables' && (
                <>
                  <Field label={t('tool.pages')} hint={t('tool.pagesHint')}>
                    <Input
                      value={String(options.pages ?? '1-z')}
                      onChange={(event) => setOptions({ ...options, pages: event.target.value })}
                    />
                  </Field>
                  <Field label={t('tool.tableFormat')}>
                    <Select
                      value={String(options.format ?? 'csv')}
                      onChange={(event) => setOptions({ ...options, format: event.target.value })}
                    >
                      <option value="csv">{t('tool.tableCsv')}</option>
                      <option value="xlsx">{t('tool.tableXlsx')}</option>
                      <option value="json">JSON</option>
                      <option value="md">Markdown</option>
                    </Select>
                  </Field>
                  <div className="grid grid-cols-2 gap-2">
                    <Field label={t('tool.tableMinRows')}>
                      <Input
                        type="number"
                        min={2}
                        max={50}
                        value={Number(options.min_rows ?? 2)}
                        onChange={(event) =>
                          setOptions({ ...options, min_rows: Number(event.target.value) })
                        }
                      />
                    </Field>
                    <Field label={t('tool.tableMinColumns')}>
                      <Input
                        type="number"
                        min={2}
                        max={30}
                        value={Number(options.min_columns ?? 2)}
                        onChange={(event) =>
                          setOptions({ ...options, min_columns: Number(event.target.value) })
                        }
                      />
                    </Field>
                  </div>
                  <Alert tone="info">{t('tool.tableHint')}</Alert>
                </>
              )}
              {tool.kind === 'pdf_to_images' && (
                <>
                  <Field label={t('tool.pages')} hint={t('tool.pagesHint')}>
                    <Input
                      value={String(options.pages ?? '1-z')}
                      onChange={(event) => setOptions({ ...options, pages: event.target.value })}
                    />
                  </Field>
                  <div className="grid grid-cols-2 gap-2">
                    <Field label={t('tool.format')}>
                      <Select
                        value={String(options.format ?? 'png')}
                        onChange={(event) => setOptions({ ...options, format: event.target.value })}
                      >
                        <option value="png">{t('tool.png')}</option>
                        <option value="jpeg">{t('tool.jpeg')}</option>
                      </Select>
                    </Field>
                    <Field label={t('tool.dpi')}>
                      <Input
                        type="number"
                        min={72}
                        max={300}
                        value={Number(options.dpi ?? 150)}
                        onChange={(event) =>
                          setOptions({ ...options, dpi: Number(event.target.value) })
                        }
                      />
                    </Field>
                  </div>
                </>
              )}
              {(tool.kind === 'nup' || tool.kind === 'booklet') && (
                <>
                  {tool.kind === 'nup' && (
                    <div className="grid grid-cols-2 gap-2">
                      <Field label={t('tool.columns')}>
                        <Select
                          value={String(options.cols ?? 2)}
                          onChange={(event) =>
                            setOptions({ ...options, cols: Number(event.target.value) })
                          }
                        >
                          {[1, 2, 3, 4].map((value) => (
                            <option key={value} value={value}>{value}</option>
                          ))}
                        </Select>
                      </Field>
                      <Field label={t('tool.rows')}>
                        <Select
                          value={String(options.rows ?? 2)}
                          onChange={(event) =>
                            setOptions({ ...options, rows: Number(event.target.value) })
                          }
                        >
                          {[1, 2, 3, 4].map((value) => (
                            <option key={value} value={value}>{value}</option>
                          ))}
                        </Select>
                      </Field>
                    </div>
                  )}
                  <Field label={t('tool.pageSize')}>
                    <Select
                      value={String(options.page_size ?? 'a4')}
                      onChange={(event) => setOptions({ ...options, page_size: event.target.value })}
                    >
                      <option value="a4">A4</option>
                      <option value="letter">Letter</option>
                      <option value="auto">{t('tool.auto')}</option>
                    </Select>
                  </Field>
                  <Checkbox
                    checked={Boolean(options.landscape ?? true)}
                    onChange={(checked) => setOptions({ ...options, landscape: checked })}
                    label={t('tool.landscape')}
                  />
                  <div className="grid grid-cols-2 gap-2">
                    <Field label={t('tool.margin')}>
                      <Input
                        type="number"
                        min={0}
                        max={40}
                        value={Number(options.margin_mm ?? 8)}
                        onChange={(event) =>
                          setOptions({ ...options, margin_mm: Number(event.target.value) })
                        }
                      />
                    </Field>
                    <Field label={t('tool.gap')}>
                      <Input
                        type="number"
                        min={0}
                        max={40}
                        value={Number(options.gap_mm ?? 6)}
                        onChange={(event) =>
                          setOptions({ ...options, gap_mm: Number(event.target.value) })
                        }
                      />
                    </Field>
                  </div>
                  <Alert tone="info">
                    {tool.kind === 'booklet' ? t('tool.bookletHint') : t('tool.nupHint')}
                  </Alert>
                </>
              )}
              {tool.kind === 'crop_pages' && (
                <>
                  <Field label={t('tool.cropMargin')}>
                    <Input
                      type="number"
                      min={1}
                      max={100}
                      value={Number(options.margin_mm ?? 10)}
                      onChange={(event) =>
                        setOptions({ ...options, margin_mm: Number(event.target.value) })
                      }
                    />
                  </Field>
                  <Field label={t('tool.cropPages')} hint={t('tool.pagesHint')}>
                    <Input
                      value={String(options.pages ?? '1-z')}
                      onChange={(event) => setOptions({ ...options, pages: event.target.value })}
                    />
                  </Field>
                </>
              )}
              {tool.kind === 'extract_attachments' && (
                <Alert tone="info">{t('tool.extract_attachmentsDesc')}</Alert>
              )}
              {tool.kind === 'watermark' && (
                <>
                  <Field label={t('tool.watermarkText')}>
                    <Input
                      value={String(options.text ?? 'CONFIDENTIAL')}
                      onChange={(event) => setOptions({ ...options, text: event.target.value })}
                    />
                  </Field>
                  <div className="grid grid-cols-2 gap-2">
                    <Field label={t('tool.watermarkOpacity')}>
                      <Input
                        type="number"
                        min={1}
                        max={100}
                        value={Number(options.opacity ?? 18)}
                        onChange={(event) =>
                          setOptions({ ...options, opacity: Number(event.target.value) })
                        }
                      />
                    </Field>
                    <Field label={t('tool.watermarkAngle')}>
                      <Input
                        type="number"
                        min={-90}
                        max={90}
                        value={Number(options.rotation ?? 45)}
                        onChange={(event) =>
                          setOptions({ ...options, rotation: Number(event.target.value) })
                        }
                      />
                    </Field>
                  </div>
                  <div className="grid grid-cols-2 gap-2">
                    <Field label={t('tool.fontSize')}>
                      <Input
                        type="number"
                        min={8}
                        max={200}
                        value={Number(options.fontSize ?? 58)}
                        onChange={(event) =>
                          setOptions({ ...options, fontSize: Number(event.target.value) })
                        }
                      />
                    </Field>
                    <Field label={t('editor.color')}>
                      <Input
                        type="color"
                        className="p-1"
                        value={String(options.color ?? '#6b7280')}
                        onChange={(event) => setOptions({ ...options, color: event.target.value })}
                      />
                    </Field>
                  </div>
                  <Field label={t('tool.pages')} hint={t('tool.pagesHint')}>
                    <Input
                      value={String(options.target_pages ?? '')}
                      placeholder="1-z"
                      onChange={(event) => setOptions({ ...options, target_pages: event.target.value })}
                    />
                  </Field>
                  <div className="grid grid-cols-2 gap-2">
                    <Checkbox
                      checked={Boolean(options.tiled ?? false)}
                      onChange={(checked) => setOptions({ ...options, tiled: checked })}
                      label="Tile pattern"
                    />
                    <Checkbox
                      checked={Boolean(options.underlay ?? false)}
                      onChange={(checked) => setOptions({ ...options, underlay: checked })}
                      label="Behind content"
                    />
                    <Checkbox
                      checked={Boolean(options.skip_first ?? false)}
                      onChange={(checked) => setOptions({ ...options, skip_first: checked })}
                      label="Skip first page"
                    />
                  </div>
                </>
              )}
              {tool.kind === 'page_numbers' && (
                <>
                  <Field label={t('tool.pageNumberText')} hint="{n}, {total}, {n:06d}">
                    <Input
                      value={String(options.text ?? 'Page {n} of {total}')}
                      onChange={(event) => setOptions({ ...options, text: event.target.value })}
                    />
                  </Field>
                  <div className="grid grid-cols-2 gap-2">
                    <Field label={t('tool.position')}>
                      <Select
                        value={String(options.position ?? 'bottom-center')}
                        onChange={(event) =>
                          setOptions({ ...options, position: event.target.value })
                        }
                      >
                        <option value="bottom-center">{t('tool.bottomCenter')}</option>
                        <option value="bottom-left">{t('tool.bottomLeft')}</option>
                        <option value="bottom-right">{t('tool.bottomRight')}</option>
                        <option value="top-center">{t('tool.topCenter')}</option>
                        <option value="top-left">{t('tool.topLeft')}</option>
                        <option value="top-right">{t('tool.topRight')}</option>
                      </Select>
                    </Field>
                    <Field label={t('tool.fontSize')}>
                      <Input
                        type="number"
                        min={6}
                        max={72}
                        value={Number(options.fontSize ?? 10)}
                        onChange={(event) =>
                          setOptions({ ...options, fontSize: Number(event.target.value) })
                        }
                      />
                    </Field>
                  </div>
                  <div className="grid grid-cols-2 gap-2">
                    <Field label={t('tool.startAt')}>
                      <Input
                        type="number"
                        min={0}
                        value={Number(options.start ?? 1)}
                        onChange={(event) =>
                          setOptions({ ...options, start: Number(event.target.value) })
                        }
                      />
                    </Field>
                    <Field label={t('editor.color')}>
                      <Input
                        type="color"
                        className="p-1"
                        value={String(options.color ?? '#374151')}
                        onChange={(event) => setOptions({ ...options, color: event.target.value })}
                      />
                    </Field>
                  </div>
                  <Field label={t('tool.pages')} hint={t('tool.pagesHint')}>
                    <Input
                      value={String(options.target_pages ?? '')}
                      placeholder="1-z"
                      onChange={(event) => setOptions({ ...options, target_pages: event.target.value })}
                    />
                  </Field>
                  <div className="grid grid-cols-2 gap-2">
                    <Checkbox
                      checked={Boolean(options.skip_first ?? false)}
                      onChange={(checked) => setOptions({ ...options, skip_first: checked })}
                      label="Skip first page"
                    />
                    <Checkbox
                      checked={Boolean(options.mirror_even ?? false)}
                      onChange={(checked) => setOptions({ ...options, mirror_even: checked })}
                      label="Mirror even pages"
                    />
                  </div>
                </>
              )}
              {tool.kind === 'split_bookmarks' && (
                <div className="grid grid-cols-2 gap-2">
                  <Field label="Bookmark depth">
                    <Input
                      type="number"
                      min={1}
                      max={4}
                      value={Number(options.level ?? 1)}
                      onChange={(event) => setOptions({ ...options, level: Number(event.target.value) })}
                    />
                  </Field>
                  <Field label="Max parts">
                    <Input
                      type="number"
                      min={2}
                      max={100}
                      value={Number(options.max_parts ?? 50)}
                      onChange={(event) => setOptions({ ...options, max_parts: Number(event.target.value) })}
                    />
                  </Field>
                </div>
              )}
              {tool.kind === 'split_size' && (
                <Field label="Max part size (MB)">
                  <Input
                    type="number"
                    min={0.5}
                    max={100}
                    step={0.5}
                    value={Number(options.max_mb ?? 5)}
                    onChange={(event) => setOptions({ ...options, max_mb: Number(event.target.value) })}
                  />
                </Field>
              )}
              {tool.kind === 'scan_cleanup' && (
                <>
                  <div className="grid grid-cols-2 gap-2">
                    <Field label="Color mode">
                      <Select
                        value={String(options.mode ?? 'grayscale')}
                        onChange={(event) => setOptions({ ...options, mode: event.target.value })}
                      >
                        <option value="grayscale">Grayscale</option>
                        <option value="bw">Black & White</option>
                        <option value="color">Color</option>
                      </Select>
                    </Field>
                    <Field label={t('tool.dpi')}>
                      <Input
                        type="number"
                        min={100}
                        max={300}
                        value={Number(options.dpi ?? 200)}
                        onChange={(event) => setOptions({ ...options, dpi: Number(event.target.value) })}
                      />
                    </Field>
                  </div>
                  <div className="grid grid-cols-2 gap-2">
                    <Checkbox
                      checked={Boolean(options.autocontrast ?? true)}
                      onChange={(checked) => setOptions({ ...options, autocontrast: checked })}
                      label="Auto-contrast"
                    />
                    <Checkbox
                      checked={Boolean(options.auto_crop ?? false)}
                      onChange={(checked) => setOptions({ ...options, auto_crop: checked })}
                      label="Trim borders"
                    />
                    <Checkbox
                      checked={Boolean(options.deskew ?? true)}
                      onChange={(checked) => setOptions({ ...options, deskew: checked })}
                      label={t('tool.deskew')}
                    />
                    <Checkbox
                      checked={Boolean(options.ocr ?? false)}
                      onChange={(checked) => setOptions({ ...options, ocr: checked })}
                      label="Run OCR"
                    />
                  </div>
                  {Boolean(options.ocr) && (
                    <Field label={t('tool.language')}>
                      <Select
                        value={String(options.language ?? 'ron+eng')}
                        onChange={(event) => setOptions({ ...options, language: event.target.value })}
                      >
                        <option value="ron+eng">Română + English</option>
                        <option value="ron">Română</option>
                        <option value="eng">English</option>
                      </Select>
                    </Field>
                  )}
                </>
              )}
              {tool.kind === 'metadata_edit' && (
                <>
                  {['title', 'author', 'subject', 'keywords', 'creator', 'producer'].map((field) => (
                    <Field key={field} label={t(`tool.meta${field[0].toUpperCase()}${field.slice(1)}`)}>
                      <Input
                        value={String(options[field] ?? '')}
                        onChange={(event) => setOptions({ ...options, [field]: event.target.value })}
                      />
                    </Field>
                  ))}
                </>
              )}
              {tool.kind === 'sanitize' && (
                <>
                  <Checkbox
                    checked={Boolean(options.remove_forms ?? true)}
                    onChange={(checked) => setOptions({ ...options, remove_forms: checked })}
                    label={t('tool.removeForms')}
                  />
                  <Checkbox
                    checked={Boolean(options.remove_annotations ?? false)}
                    onChange={(checked) => setOptions({ ...options, remove_annotations: checked })}
                    label={t('tool.removeAnnotations')}
                  />
                </>
              )}
              {(tool.kind === 'encrypt' || tool.kind === 'decrypt') && (
                <>
                  <Field label={t('tool.password')} required>
                    <Input
                      type="password"
                      value={password}
                      onChange={(event) => setPassword(event.target.value)}
                      autoComplete="new-password"
                    />
                  </Field>
                  {tool.kind === 'encrypt' && (
                    <>
                      <Field label={t('tool.passwordConfirm')} required>
                        <Input
                          type="password"
                          value={passwordConfirm}
                          onChange={(event) => setPasswordConfirm(event.target.value)}
                          autoComplete="new-password"
                        />
                      </Field>
                      <Checkbox
                        checked={Boolean(options.allow_print ?? true)}
                        onChange={(checked) => setOptions({ ...options, allow_print: checked })}
                        label={t('tool.allowPrint')}
                      />
                      <Checkbox
                        checked={Boolean(options.allow_copy ?? false)}
                        onChange={(checked) => setOptions({ ...options, allow_copy: checked })}
                        label={t('tool.allowCopy')}
                      />
                    </>
                  )}
                  <p className="text-[11px] text-muted">{t('tool.passwordHint')}</p>
                </>
              )}
              {tool.kind === 'insert_blank' && (
                <div className="grid grid-cols-2 gap-2">
                  <Field label={t('tool.blankAfter')}>
                    <Input
                      type="number"
                      min={0}
                      max={primary?.page_count ?? 1}
                      value={Number(options.after_page ?? primary?.page_count ?? 0)}
                      onChange={(event) =>
                        setOptions({ ...options, after_page: Number(event.target.value) })
                      }
                    />
                  </Field>
                  <Field label={t('tool.blankCount')}>
                    <Input
                      type="number"
                      min={1}
                      max={20}
                      value={Number(options.count ?? 1)}
                      onChange={(event) => setOptions({ ...options, count: Number(event.target.value) })}
                    />
                  </Field>
                </div>
              )}
              {tool.kind === 'redact' && primary && (
                <>
                  <div className="space-y-2 rounded-lg border border-line bg-surface-2/40 p-3">
                    <p className="text-xs font-semibold text-ink">
                      {language === 'ro' ? 'Detectare automată date sensibile (PII)' : 'Auto-detect sensitive data (PII)'}
                    </p>
                    <div className="flex flex-wrap gap-2 text-xs">
                      {(['email', 'iban', 'cnp', 'card', 'phone'] as const).map((pattern) => {
                        const checked = piiPatterns.includes(pattern);
                        return (
                          <label key={pattern} className="inline-flex items-center gap-1.5 rounded border border-line bg-surface px-2 py-1">
                            <input
                              type="checkbox"
                              checked={checked}
                              onChange={(event) =>
                                setPiiPatterns((current) =>
                                  event.target.checked
                                    ? [...new Set([...current, pattern])]
                                    : current.filter((item) => item !== pattern),
                                )
                              }
                              className="size-3.5 accent-[var(--accent)]"
                            />
                            <span className="uppercase">{pattern}</span>
                          </label>
                        );
                      })}
                    </div>
                    <Field
                      label={t('tool.redactionTerms')}
                      hint={t('tool.redactionTermsHint')}
                    >
                      <Input
                        value={String(options.terms ?? '')}
                        onChange={(event) => setOptions({ ...options, terms: event.target.value })}
                        placeholder="SECRET, classified"
                      />
                    </Field>
                    <Button
                      variant="outline"
                      size="sm"
                      loading={piiSearching}
                      onClick={() => void runPiiSearch()}
                    >
                      {language === 'ro' ? 'Scanează documentul' : 'Scan document'}
                    </Button>
                    {piiMatches.length > 0 && (
                      <div className="space-y-2 pt-2">
                        <ul className="max-h-40 space-y-1 overflow-y-auto rounded border border-line bg-surface p-2 text-[11px]">
                          {piiMatches.map((match, idx) => (
                            <li key={idx} className="flex items-center gap-2">
                              <input
                                type="checkbox"
                                checked={piiSelected.has(idx)}
                                onChange={(event) =>
                                  setPiiSelected((current) => {
                                    const next = new Set(current);
                                    if (event.target.checked) next.add(idx);
                                    else next.delete(idx);
                                    return next;
                                  })
                                }
                                className="size-3.5 accent-[var(--accent)]"
                              />
                              <span className="rounded bg-surface-2 px-1 font-mono uppercase">{match.label}</span>
                              <span className="text-muted">p.{match.page}</span>
                              <span className="min-w-0 flex-1 truncate font-mono">{match.match}</span>
                            </li>
                          ))}
                        </ul>
                        <Button size="sm" disabled={piiSelected.size === 0} onClick={applyPiiMatches}>
                          {language === 'ro' ? `Aplică ${piiSelected.size} selecții` : `Apply ${piiSelected.size} boxes`}
                        </Button>
                      </div>
                    )}
                  </div>
                  <RedactionPanel
                    doc={primary}
                    pages={redactions}
                    onChange={setRedactions}
                  />
                </>
              )}
              {tool.kind === 'fill_forms' && primary && (
                <>
                  {formFields.length === 0 ? (
                    <p className="text-sm text-muted">{t('tool.formNoFields')}</p>
                  ) : (
                    formFields.map((field) => (
                      <Field
                        key={field.name}
                        label={field.name}
                        required={field.required}
                      >
                        {field.type === 'checkbox' ? (
                          <Checkbox
                            checked={['Yes', 'On', 'true', '1'].includes(
                              String(formValues[field.name] ?? ''),
                            )}
                            onChange={(checked) =>
                              setFormValues({
                                ...formValues,
                                [field.name]: checked ? 'Yes' : 'Off',
                              })
                            }
                            disabled={field.read_only}
                            label={t('workflows.formChecked')}
                          />
                        ) : field.type === 'radio' || field.type === 'choice' ? (
                          <Select
                            multiple={field.multi_select}
                            value={formValues[field.name] ?? ''}
                            onChange={(event) =>
                              setFormValues({
                                ...formValues,
                                [field.name]: field.multi_select
                                  ? Array.from(event.target.selectedOptions, (option) => option.value)
                                  : event.target.value,
                              })
                            }
                            disabled={field.read_only}
                          >
                            {!field.multi_select && <option value="">—</option>}
                            {(field.choices ?? (field.options ?? []).map((option) => ({ value: option, label: option }))).map((option, index) => (
                              <option key={index} value={option.value}>
                                {option.label}
                              </option>
                            ))}
                          </Select>
                        ) : field.multiline ? (
                          <Textarea
                            rows={4}
                            value={String(formValues[field.name] ?? '')}
                            maxLength={field.max_length}
                            onChange={(event) =>
                              setFormValues({ ...formValues, [field.name]: event.target.value })
                            }
                            disabled={field.read_only}
                          />
                        ) : (
                          <Input
                            value={String(formValues[field.name] ?? '')}
                            maxLength={field.max_length}
                            onChange={(event) =>
                              setFormValues({ ...formValues, [field.name]: event.target.value })
                            }
                            disabled={field.read_only}
                          />
                        )}
                      </Field>
                    ))
                  )}
                </>
              )}
              {tool.kind === 'compare' && (
                <div className="space-y-2">
                  <Alert tone="info">{t('tool.compareHint')}</Alert>
                  {selectedDocs.length > 0 && (
                    <div className="grid gap-1 text-xs text-muted">
                      <p><strong>Left (A):</strong> {selectedDocs[0]?.name}</p>
                      <p><strong>Right (B):</strong> {selectedDocs[1]?.name ?? '—'}</p>
                    </div>
                  )}
                </div>
              )}
              {tool.kind === 'redact' && (
                <Alert tone="warning">{t('tool.redactionWarning')}</Alert>
              )}
              {tool.kind === 'sanitize' && (
                <Alert tone="warning">{t('tool.sanitizeWarning')}</Alert>
              )}
              <Checkbox
                checked={temporary}
                onChange={setTemporary}
                label={t('common.temporary')}
                description={t('common.temporaryHint')}
              />
            </div>
          </div>

          <div className="sticky bottom-20 z-10 rounded-xl border border-line bg-surface p-3 shadow-lg lg:bottom-3">
            <Button
              className="w-full"
              onClick={() => void run()}
              loading={busy}
              disabled={unavailable || !primary}
            >
              {busy ? t('tools.running') : t('tools.run')}
            </Button>
            {primary && (
              <p className="mt-2 truncate text-center text-[11px] text-muted">
                {selectedDocs.map((doc) => doc.name).join(', ')}
              </p>
            )}
          </div>
        </section>
      </div>
    </div>
  );
}
