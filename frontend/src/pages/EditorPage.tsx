import {
  useCallback,
  useEffect,
  useMemo,
  useRef,
  useState,
  type PointerEvent as ReactPointerEvent,
} from 'react';
import { Link, useNavigate, useParams, useSearchParams } from 'react-router-dom';
import {
  AlignCenterHorizontal,
  AlignCenterVertical,
  AlignEndVertical,
  AlignLeft,
  AlignRight,
  AlignStartVertical,
  ArrowDown,
  ArrowLeft,
  ArrowUp,
  BringToFront,
  ChevronLeft,
  ChevronRight,
  Circle,
  Copy,
  Eye,
  EyeOff,
  FileText,
  Group,
  Highlighter,
  ImagePlus,
  Minus,
  Move,
  Lock,
  PenLine,
  Redo2,
  Save,
  SendToBack,
  Square,
  Trash2,
  Type,
  Undo2,
  Ungroup,
  Unlock,
  ZoomIn,
  ZoomOut,
} from 'lucide-react';
import type { PDFDocumentProxy } from 'pdfjs-dist';
import { api } from '@/lib/api';
import { useI18n, errorMessage } from '@/lib/i18n';
import { usePageMeta } from '@/lib/hooks';
import { useToast } from '@/lib/toast';
import { fileToDataUrl, openPdf } from '@/lib/pdf';
import type { Doc, DraftSummary, Job } from '@/lib/types';
import {
  Alert,
  Button,
  Dialog,
  Field,
  Input,
  Select,
  Spinner,
  Textarea,
} from '@/components/ui';
import { cn, clamp, isSafeImageDataUrl, safeStorageGet, safeStorageSet, uid } from '@/lib/utils';

type Tool = 'select' | 'text' | 'image' | 'rect' | 'ellipse' | 'line' | 'highlight' | 'ink' | 'signature';

type ObjectType =
  | 'text'
  | 'image'
  | 'rect'
  | 'ellipse'
  | 'line'
  | 'highlight'
  | 'ink';

interface EditorObject {
  id: string;
  type: ObjectType;
  groupId?: string | null;
  locked?: boolean;
  hidden?: boolean;
  x: number;
  y: number;
  w: number;
  h: number;
  opacity?: number;
  color?: string;
  strokeColor?: string;
  strokeWidth?: number;
  fill?: boolean;
  stroke?: boolean;
  text?: string;
  fontSize?: number;
  fontFamily?: string;
  align?: 'left' | 'center' | 'right';
  bold?: boolean;
  italic?: boolean;
  underline?: boolean;
  lineHeight?: number;
  background?: string;
  borderColor?: string;
  borderWidth?: number;
  rotation?: number;
  aspectLocked?: boolean;
  dataUrl?: string;
  points?: Array<[number, number]>;
  x2?: number;
  y2?: number;
}

type PageObjects = Record<number, EditorObject[]>;

interface DragState {
  mode: 'move' | 'resize' | 'draw' | 'ink' | 'select';
  pointerId: number;
  start: { x: number; y: number };
  initial?: EditorObject;
  initialObjects?: EditorObject[];
  snapshot: PageObjects;
  objectId?: string;
}

const EMPTY_PAGE: EditorObject[] = [];
const IMAGE_LIMIT = 6 * 1024 * 1024;
const ALLOWED_IMAGE_MIMES = new Set(['image/png', 'image/jpeg', 'image/webp']);
const SIGNATURE_VAULT_KEY = 'docforge.signatureVault';
const COLOR_SWATCHES = ['#111827', '#0f766e', '#b91c1c', '#b45309', '#1d4ed8', '#15803d', '#6d28d9', '#fde68a', '#ffffff'];

function loadSignatureVault(): string[] {
  const raw = safeStorageGet('local', SIGNATURE_VAULT_KEY);
  if (!raw) return [];
  try {
    const parsed = JSON.parse(raw);
    return Array.isArray(parsed) ? parsed.filter(isSafeImageDataUrl).slice(0, 5) : [];
  } catch {
    return [];
  }
}

function saveSignatureVault(items: string[]) {
  safeStorageSet('local', SIGNATURE_VAULT_KEY, JSON.stringify(items.filter(isSafeImageDataUrl).slice(0, 5)));
}

function clonePages(pages: PageObjects): PageObjects {
  return JSON.parse(JSON.stringify(pages)) as PageObjects;
}

function boundingBox(object: EditorObject) {
  if (object.type === 'line') {
    const x2 = object.x2 ?? object.x + object.w;
    const y2 = object.y2 ?? object.y + object.h;
    return {
      x: Math.min(object.x, x2),
      y: Math.min(object.y, y2),
      w: Math.abs(x2 - object.x),
      h: Math.abs(y2 - object.y),
    };
  }
  if (object.type === 'ink' && object.points?.length) {
    const xs = object.points.map(([x]) => x);
    const ys = object.points.map(([, y]) => y);
    const x = Math.min(...xs);
    const y = Math.min(...ys);
    return { x, y, w: Math.max(...xs) - x, h: Math.max(...ys) - y };
  }
  return { x: object.x, y: object.y, w: object.w, h: object.h };
}

function EditorThumb({
  pdf,
  pageNumber,
  active,
  onClick,
}: {
  pdf: PDFDocumentProxy;
  pageNumber: number;
  active: boolean;
  onClick: () => void;
}) {
  const ref = useRef<HTMLButtonElement>(null);
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const [visible, setVisible] = useState(false);

  useEffect(() => {
    const node = ref.current;
    if (!node) return;
    const observer = new IntersectionObserver(
      (entries) => entries.some((entry) => entry.isIntersecting) && setVisible(true),
      { rootMargin: '300px' },
    );
    observer.observe(node);
    return () => observer.disconnect();
  }, []);

  useEffect(() => {
    if (!visible) return;
    let cancelled = false;
    let renderTask: { cancel: () => void } | null = null;
    const canvas = canvasRef.current;
    (async () => {
      const page = await pdf.getPage(pageNumber);
      if (cancelled || !canvas) return;
      const viewport = page.getViewport({ scale: 0.18 });
      const ratio = Math.min(window.devicePixelRatio || 1, 2);
      canvas.width = Math.floor(viewport.width * ratio);
      canvas.height = Math.floor(viewport.height * ratio);
      const context = canvas.getContext('2d');
      if (!context) return;
      const task = page.render({
        canvas,
        canvasContext: context,
        viewport,
        transform: ratio === 1 ? undefined : [ratio, 0, 0, ratio, 0, 0],
      });
      renderTask = task;
      await task.promise.catch(() => undefined);
    })();
    return () => {
      cancelled = true;
      renderTask?.cancel();
    };
  }, [pdf, pageNumber, visible]);

  return (
    <button
      ref={ref}
      type="button"
      onClick={onClick}
      className={cn(
        'flex w-full flex-col items-center gap-1 rounded-lg border p-1.5 text-[10px]',
        active
          ? 'border-accent bg-accent/5 text-accent'
          : 'border-transparent text-muted hover:bg-surface-2',
      )}
      aria-label={`Page ${pageNumber}`}
    >
      <canvas ref={canvasRef} className="w-full rounded border border-line/60 bg-white" />
      {pageNumber}
    </button>
  );
}

function SignatureDialog({
  open,
  onClose,
  onUse,
}: {
  open: boolean;
  onClose: () => void;
  onUse: (dataUrl: string) => void;
}) {
  const { t } = useI18n();
  const [mode, setMode] = useState<'draw' | 'type'>('draw');
  const [name, setName] = useState('');
  const [vault, setVault] = useState<string[]>([]);
  const [saveToVault, setSaveToVault] = useState(true);
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const drawing = useRef(false);
  const last = useRef<{ x: number; y: number } | null>(null);

  useEffect(() => {
    if (!open) return;
    setVault(loadSignatureVault());
    const canvas = canvasRef.current;
    if (!canvas) return;
    const context = canvas.getContext('2d');
    if (!context) return;
    context.clearRect(0, 0, canvas.width, canvas.height);
    context.lineWidth = 3;
    context.lineCap = 'round';
    context.strokeStyle = '#111827';
  }, [open]);

  const point = (event: ReactPointerEvent<HTMLCanvasElement>) => {
    const canvas = event.currentTarget;
    const rect = canvas.getBoundingClientRect();
    return {
      x: ((event.clientX - rect.left) / rect.width) * canvas.width,
      y: ((event.clientY - rect.top) / rect.height) * canvas.height,
    };
  };

  const generateTyped = () => {
    const canvas = canvasRef.current;
    if (!canvas) return '';
    const context = canvas.getContext('2d');
    if (!context) return '';
    context.clearRect(0, 0, canvas.width, canvas.height);
    context.fillStyle = '#111827';
    context.font = 'italic 64px "DejaVu Serif", Georgia, serif';
    context.textAlign = 'center';
    context.textBaseline = 'middle';
    context.fillText(name || 'Signature', canvas.width / 2, canvas.height / 2, canvas.width - 40);
    return canvas.toDataURL('image/png');
  };

  return (
    <Dialog
      open={open}
      onClose={onClose}
      title={t('editor.signatureTitle')}
      size="lg"
      footer={
        <>
          <Button variant="ghost" onClick={onClose}>
            {t('common.cancel')}
          </Button>
          <Button
            variant="outline"
            onClick={() => {
              const context = canvasRef.current?.getContext('2d');
              if (context && canvasRef.current)
                context.clearRect(0, 0, canvasRef.current.width, canvasRef.current.height);
            }}
          >
            {t('editor.clear')}
          </Button>
          <Button
            onClick={() => {
              const dataUrl =
                mode === 'type' ? generateTyped() : canvasRef.current?.toDataURL('image/png');
              if (dataUrl && isSafeImageDataUrl(dataUrl)) {
                if (saveToVault) {
                  const next = [dataUrl, ...vault.filter((item) => item !== dataUrl)].slice(0, 5);
                  setVault(next);
                  saveSignatureVault(next);
                }
                onUse(dataUrl);
              }
              onClose();
            }}
          >
            {t('editor.useSignature')}
          </Button>
        </>
      }
    >
      <div className="flex gap-2">
        <Button
          variant={mode === 'draw' ? 'secondary' : 'ghost'}
          size="sm"
          onClick={() => setMode('draw')}
        >
          {t('editor.signatureDraw')}
        </Button>
        <Button
          variant={mode === 'type' ? 'secondary' : 'ghost'}
          size="sm"
          onClick={() => setMode('type')}
        >
          {t('editor.signatureType')}
        </Button>
      </div>
      {mode === 'type' && (
        <div className="mt-4">
          <Field label={t('editor.signatureName')}>
            <Input value={name} onChange={(event) => setName(event.target.value)} />
          </Field>
        </div>
      )}
      <canvas
        ref={canvasRef}
        width={900}
        height={300}
        className={cn(
          'mt-4 w-full touch-none rounded-lg border border-line bg-white',
          mode === 'draw' ? 'cursor-crosshair' : 'cursor-default',
        )}
        aria-label={t('editor.signatureTitle')}
        onPointerDown={(event) => {
          if (mode !== 'draw') return;
          drawing.current = true;
          event.currentTarget.setPointerCapture(event.pointerId);
          const p = point(event);
          last.current = p;
          const context = event.currentTarget.getContext('2d');
          if (context) {
            context.beginPath();
            context.moveTo(p.x, p.y);
          }
        }}
        onPointerMove={(event) => {
          if (!drawing.current || !last.current) return;
          const context = event.currentTarget.getContext('2d');
          if (!context) return;
          const p = point(event);
          context.lineTo(p.x, p.y);
          context.stroke();
          last.current = p;
        }}
        onPointerUp={() => {
          drawing.current = false;
          last.current = null;
        }}
        onPointerLeave={() => {
          drawing.current = false;
          last.current = null;
        }}
      />
      <label className="mt-3 flex items-center gap-2 text-xs text-muted">
        <input
          type="checkbox"
          checked={saveToVault}
          onChange={(event) => setSaveToVault(event.target.checked)}
          className="size-4 accent-[var(--accent)]"
        />
        {t('editor.saveSignatureBrowser')}
      </label>
      {vault.length > 0 && (
        <div className="mt-4 border-t border-line pt-3">
          <p className="text-[10px] font-semibold uppercase tracking-wide text-muted">
            {t('editor.savedSignatures')}
          </p>
          <div className="mt-2 grid grid-cols-2 gap-2 sm:grid-cols-3">
            {vault.map((sig, index) => (
              <div key={index} className="group relative rounded-lg border border-line bg-white p-1.5">
                <button
                  type="button"
                  onClick={() => {
                    onUse(sig);
                    onClose();
                  }}
                  className="block w-full"
                  aria-label={`Use saved signature ${index + 1}`}
                >
                  <img src={sig} alt="" className="h-12 w-full object-contain" />
                </button>
                <button
                  type="button"
                  onClick={() => {
                    const next = vault.filter((_, i) => i !== index);
                    setVault(next);
                    saveSignatureVault(next);
                  }}
                  aria-label={`Delete saved signature ${index + 1}`}
                  className="absolute right-1 top-1 rounded bg-surface/90 p-0.5 text-muted hover:text-danger"
                >
                  <Trash2 className="size-3" />
                </button>
              </div>
            ))}
          </div>
        </div>
      )}
    </Dialog>
  );
}

export function EditorPage() {
  const { id = '' } = useParams();
  const { t, language } = useI18n();
  const navigate = useNavigate();
  const [searchParams] = useSearchParams();
  const toast = useToast();
  const [doc, setDoc] = useState<Doc | null>(null);
  const [pdf, setPdf] = useState<PDFDocumentProxy | null>(null);
  const [numPages, setNumPages] = useState(0);
  const [pageNumber, setPageNumber] = useState(1);
  const [pages, setPages] = useState<PageObjects>({});
  const [history, setHistory] = useState<PageObjects[]>([]);
  const [future, setFuture] = useState<PageObjects[]>([]);
  const [tool, setTool] = useState<Tool>('select');
  const [selectedIds, setSelectedIds] = useState<string[]>([]);
  const [selectionBox, setSelectionBox] = useState<{ x: number; y: number; w: number; h: number } | null>(null);
  const [fitWidth, setFitWidth] = useState(true);
  const [zoom, setZoom] = useState(1.2);
  const [scale, setScale] = useState(1);
  const [pageSize, setPageSize] = useState({ width: 595, height: 842 });
  const [containerWidth, setContainerWidth] = useState(800);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  const [saving, setSaving] = useState(false);
  const [signatureOpen, setSignatureOpen] = useState(false);
  const [imageInput, setImageInput] = useState<HTMLInputElement | null>(null);
  const [signatureWarning, setSignatureWarning] = useState(false);
  const [draftId, setDraftId] = useState<string | null>(null);
  const [draftVersion, setDraftVersion] = useState(1);
  const [draftName, setDraftName] = useState('');
  const [draftReady, setDraftReady] = useState(false);
  const [dirty, setDirty] = useState(false);
  const [lastSaved, setLastSaved] = useState('');
  const [savingDraft, setSavingDraft] = useState(false);
  const [draftConflict, setDraftConflict] = useState(false);
  const [editingTextId, setEditingTextId] = useState<string | null>(null);
  const [revision, setRevision] = useState(0);
  const savedRevision = useRef(0);
  const lastTextUndoAt = useRef(0);
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const pageRef = useRef<HTMLDivElement>(null);
  const scrollRef = useRef<HTMLDivElement>(null);
  const drag = useRef<DragState | null>(null);
  const clipboard = useRef<EditorObject[]>([]);
  const loadTask = useRef<ReturnType<typeof openPdf> | null>(null);
  usePageMeta({ title: `${t('page.editor')} — DocForge`, noindex: true });

  const setSelectedId = useCallback(
    (id: string | null) => setSelectedIds(id ? [id] : []),
    [],
  );
  const selectedId = selectedIds.length > 0 ? selectedIds[selectedIds.length - 1] : null;
  const pageObjects = pages[pageNumber] ?? EMPTY_PAGE;
  const selected = useMemo(
    () => (selectedId ? pageObjects.find((item) => item.id === selectedId) ?? null : null),
    [pageObjects, selectedId],
  );
  const selectedObjects = useMemo(
    () => pageObjects.filter((item) => selectedIds.includes(item.id)),
    [pageObjects, selectedIds],
  );

  useEffect(() => {
    let active = true;
    setLoading(true);
    api<Doc>(`/documents/${id}`)
      .then((value) => {
        if (!active) return;
        setDoc(value);
        if (value.status !== 'ready' || value.mime !== 'application/pdf') {
          setError(t('error.documentNotReady'));
          setLoading(false);
          return;
        }
        const task = openPdf(value.download_url);
        loadTask.current = task;
        task.promise
          .then((document) => {
            if (!active) return;
            setPdf(document);
            setNumPages(document.numPages);
            setLoading(false);
          })
          .catch(() => {
            if (!active) return;
            setError(t('viewer.error'));
            setLoading(false);
          });
      })
      .catch((reason) => {
        if (!active) return;
        setError(errorMessage(t, reason));
        setLoading(false);
      });
    return () => {
      active = false;
      void loadTask.current?.destroy();
      loadTask.current = null;
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [id]);

  useEffect(() => {
    if (!doc || doc.status !== 'ready') return;
    let active = true;
    savedRevision.current = 0;
    setRevision(0);
    setPages({});
    setDraftReady(false);
    setDraftConflict(false);
    (async () => {
      try
      {
        const response = await api<{ drafts: DraftSummary[] }>(
          `/documents/${doc.id}/drafts`,
        );
        const requested = searchParams.get('draft');
        const summary = requested
          ? response.drafts.find((item) => item.id === requested)
          : response.drafts[0];
        if (!summary)
        {
          if (active) setDraftReady(true);
          return;
        }
        const loaded = await api<{ draft: DraftSummary }>(`/drafts/${summary.id}`);
        if (!active) return;
        const payloadPages = loaded.draft.payload?.pages ?? {};
        setPages(payloadPages as PageObjects);
        setDraftId(loaded.draft.id);
        setDraftVersion(loaded.draft.version);
        setDraftName(loaded.draft.name);
        setLastSaved(loaded.draft.updated_at);
        savedRevision.current = 0;
        setRevision(0);
        setDirty(false);
        setDraftReady(true);
        toast.info(t('editor.draftRecovered'));
      }
      catch (reason)
      {
        if (!active) return;
        setDraftReady(true);
        toast.error(t('editor.draftLoadFailed'), errorMessage(t, reason));
      }
    })();
    return () => {
      active = false;
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [doc?.id, searchParams]);

  useEffect(() => {
    if (draftReady && revision !== savedRevision.current) setDirty(true);
  }, [revision, draftReady]);

  useEffect(() => {
    const handler = (event: BeforeUnloadEvent) => {
      if (!dirty) return;
      event.preventDefault();
      event.returnValue = '';
    };
    window.addEventListener('beforeunload', handler);
    return () => window.removeEventListener('beforeunload', handler);
  }, [dirty]);

  const persistDraft = useCallback(
    async (explicit: boolean) => {
      if (!doc || !draftReady || draftConflict) return;
      const hasObjects = Object.values(pages).some(
        (objects) => Array.isArray(objects) && objects.length > 0,
      );
      if (!draftId && !hasObjects)
      {
        if (explicit) toast.info(t('editor.noObjects'));
        return;
      }
      setSavingDraft(true);
      const revAtStart = revision;
      try
      {
        const payload = { pages };
        if (draftId)
        {
          const response = await api<{ draft: DraftSummary }>(
            `/drafts/${draftId}`,
            {
              method: 'PATCH',
              json: {
                version: draftVersion,
                name: draftName,
                payload,
                page_count: numPages,
              },
            },
          );
          setDraftVersion(response.draft.version);
          setLastSaved(response.draft.updated_at);
          setDraftName(response.draft.name);
        }
        else
        {
          const response = await api<{ draft: DraftSummary }>(
            `/documents/${doc.id}/drafts`,
            {
              method: 'POST',
              json: {
                name: draftName || `${doc.name} draft`,
                payload,
                page_count: numPages,
              },
            },
          );
          setDraftId(response.draft.id);
          setDraftVersion(response.draft.version);
          setDraftName(response.draft.name);
          setLastSaved(response.draft.updated_at);
        }
        savedRevision.current = revAtStart;
        if (revision === revAtStart) setDirty(false);
        if (explicit) toast.success(t('editor.draftSaved'));
      }
      catch (reason)
      {
        const status =
          reason && typeof reason === 'object' && 'status' in reason
            ? (reason as { status: number }).status
            : 0;
        if (status === 409) setDraftConflict(true);
        else toast.error(t('common.error'), errorMessage(t, reason));
      }
      finally
      {
        setSavingDraft(false);
      }
    },
    [
      doc,
      draftReady,
      draftConflict,
      pages,
      draftId,
      draftVersion,
      draftName,
      numPages,
      revision,
      t,
      toast,
    ],
  );

  useEffect(() => {
    if (!draftReady || !dirty || draftConflict) return;
    const timer = window.setTimeout(() => void persistDraft(false), 1500);
    return () => window.clearTimeout(timer);
  }, [revision, dirty, draftReady, draftConflict, persistDraft]);

  const reloadDraft = async () => {
    if (!draftId) return;
    try
    {
      const response = await api<{ draft: DraftSummary }>(`/drafts/${draftId}`);
      const payloadPages = response.draft.payload?.pages ?? {};
      setPages(payloadPages as PageObjects);
      setDraftVersion(response.draft.version);
      setDraftName(response.draft.name);
      setLastSaved(response.draft.updated_at);
      savedRevision.current = revision;
      setDirty(false);
      setDraftConflict(false);
    }
    catch (reason)
    {
      toast.error(t('common.error'), errorMessage(t, reason));
    }
  };

  const saveAsCopy = async () => {
    if (!doc) return;
    const revAtStart = revision;
    try
    {
      const response = await api<{ draft: DraftSummary }>(
        `/documents/${doc.id}/drafts`,
        {
          method: 'POST',
          json: {
            name: `${draftName || doc.name} copy`,
            payload: { pages },
            page_count: numPages,
          },
        },
      );
      setDraftId(response.draft.id);
      setDraftVersion(response.draft.version);
      setDraftName(response.draft.name);
      setLastSaved(response.draft.updated_at);
      savedRevision.current = revAtStart;
      setDirty(false);
      setDraftConflict(false);
      toast.success(t('editor.draftSaved'));
    }
    catch (reason)
    {
      toast.error(t('common.error'), errorMessage(t, reason));
    }
  };

  useEffect(() => {
    const node = scrollRef.current;
    if (!node) return;
    const observer = new ResizeObserver((entries) => {
      const rect = entries[0]?.contentRect;
      if (rect) setContainerWidth(rect.width);
    });
    observer.observe(node);
    return () => observer.disconnect();
  }, []);

  useEffect(() => {
    if (!pdf) return;
    let cancelled = false;
    let task: { cancel: () => void } | null = null;
    (async () => {
      const page = await pdf.getPage(pageNumber);
      if (cancelled) return;
      const base = page.getViewport({ scale: 1 });
      const nextScale = fitWidth
        ? Math.max(0.2, (containerWidth - 64) / base.width)
        : zoom;
      const viewport = page.getViewport({ scale: nextScale });
      setScale(nextScale);
      setPageSize({ width: viewport.width, height: viewport.height });
      const canvas = canvasRef.current;
      if (!canvas) return;
      const ratio = Math.min(window.devicePixelRatio || 1, 2);
      canvas.width = Math.floor(viewport.width * ratio);
      canvas.height = Math.floor(viewport.height * ratio);
      canvas.style.width = `${viewport.width}px`;
      canvas.style.height = `${viewport.height}px`;
      const context = canvas.getContext('2d');
      if (!context) return;
      const renderTask = page.render({
        canvas,
        canvasContext: context,
        viewport,
        transform: ratio === 1 ? undefined : [ratio, 0, 0, ratio, 0, 0],
      });
      task = renderTask;
      await renderTask.promise.catch(() => undefined);
    })().catch(() => undefined);
    return () => {
      cancelled = true;
      task?.cancel();
    };
  }, [pdf, pageNumber, fitWidth, zoom, containerWidth]);

  const commit = useCallback(
    (next: PageObjects) => {
      setHistory((current) => [...current.slice(-49), clonePages(pages)]);
      setFuture([]);
      setPages(next);
      setRevision((value) => value + 1);
    },
    [pages],
  );

  const updateObject = useCallback(
    (object: EditorObject, record: boolean) => {
      const next: PageObjects = {
        ...pages,
        [pageNumber]: pageObjects.map((item) => (item.id === object.id ? object : item)),
      };
      if (record) commit(next);
      else {
        setPages(next);
        setRevision((value) => value + 1);
      }
    },
    [pages, pageObjects, pageNumber, commit],
  );

  const updateObjects = useCallback(
    (objects: EditorObject[], record: boolean) => {
      const map = new Map(objects.map((object) => [object.id, object]));
      const next: PageObjects = {
        ...pages,
        [pageNumber]: pageObjects.map((item) => map.get(item.id) ?? item),
      };
      if (record) commit(next);
      else {
        setPages(next);
        setRevision((value) => value + 1);
      }
    },
    [pages, pageObjects, pageNumber, commit],
  );

  const selectObject = useCallback(
    (object: EditorObject, additive: boolean) => {
      const groupIds = object.groupId
        ? pageObjects.filter((item) => item.groupId === object.groupId).map((item) => item.id)
        : [object.id];
      if (additive) {
        setSelectedIds((current) => {
          const allSelected = groupIds.every((id) => current.includes(id));
          return allSelected
            ? current.filter((id) => !groupIds.includes(id))
            : [...new Set([...current, ...groupIds])];
        });
      } else {
        setSelectedIds(groupIds);
      }
    },
    [pageObjects],
  );

  const groupSelected = useCallback(() => {
    if (selectedIds.length < 2) return;
    const groupId = uid();
    commit({
      ...pages,
      [pageNumber]: pageObjects.map((item) =>
        selectedIds.includes(item.id) ? { ...item, groupId } : item,
      ),
    });
  }, [pages, pageNumber, pageObjects, selectedIds, commit]);

  const ungroupSelected = useCallback(() => {
    if (selectedIds.length === 0) return;
    commit({
      ...pages,
      [pageNumber]: pageObjects.map((item) =>
        selectedIds.includes(item.id) ? { ...item, groupId: null } : item,
      ),
    });
  }, [pages, pageNumber, pageObjects, selectedIds, commit]);

  const alignSelected = (mode: 'left' | 'right' | 'top' | 'bottom' | 'hcenter' | 'vcenter') => {
    if (selectedObjects.length < 2) return;
    const boxes = selectedObjects.map((item) => ({ item, box: boundingBox(item) }));
    const minX = Math.min(...boxes.map(({ box }) => box.x));
    const maxX = Math.max(...boxes.map(({ box }) => box.x + box.w));
    const minY = Math.min(...boxes.map(({ box }) => box.y));
    const maxY = Math.max(...boxes.map(({ box }) => box.y + box.h));
    updateObjects(
      selectedObjects.map((object) => {
        const box = boundingBox(object);
        const dx =
          mode === 'left'
            ? minX - box.x
            : mode === 'right'
              ? maxX - (box.x + box.w)
              : mode === 'hcenter'
                ? (minX + maxX) / 2 - (box.x + box.w / 2)
                : 0;
        const dy =
          mode === 'top'
            ? minY - box.y
            : mode === 'bottom'
              ? maxY - (box.y + box.h)
              : mode === 'vcenter'
                ? (minY + maxY) / 2 - (box.y + box.h / 2)
                : 0;
        return {
          ...object,
          x: object.x + dx,
          y: object.y + dy,
          x2: object.x2 !== undefined ? object.x2 + dx : undefined,
          y2: object.y2 !== undefined ? object.y2 + dy : undefined,
          points: object.points?.map(([x, y]) => [x + dx, y + dy] as [number, number]),
        };
      }),
      true,
    );
  };

  const distributeSelected = (axis: 'h' | 'v') => {
    if (selectedObjects.length < 3) return;
    const boxes = selectedObjects
      .map((item) => ({ item, box: boundingBox(item) }))
      .sort((a, b) => (axis === 'h' ? a.box.x - b.box.x : a.box.y - b.box.y));
    const first = boxes[0].box;
    const last = boxes[boxes.length - 1].box;
    const total = boxes.reduce((sum, { box }) => sum + (axis === 'h' ? box.w : box.h), 0);
    const gap =
      ((axis === 'h' ? last.x + last.w - first.x : last.y + last.h - first.y) - total) /
      Math.max(1, boxes.length - 1);
    let cursor = axis === 'h' ? first.x : first.y;
    const moved = boxes.map(({ item, box }) => {
      const delta = cursor - (axis === 'h' ? box.x : box.y);
      cursor += (axis === 'h' ? box.w : box.h) + gap;
      return {
        ...item,
        x: item.x + (axis === 'h' ? delta : 0),
        y: item.y + (axis === 'v' ? delta : 0),
        x2: item.x2 !== undefined ? item.x2 + (axis === 'h' ? delta : 0) : undefined,
        y2: item.y2 !== undefined ? item.y2 + (axis === 'v' ? delta : 0) : undefined,
        points: item.points?.map(([x, y]) =>
          [x + (axis === 'h' ? delta : 0), y + (axis === 'v' ? delta : 0)] as [number, number],
        ),
      };
    });
    updateObjects(moved, true);
  };

  const reorderSelected = (action: 'front' | 'back' | 'forward' | 'backward') => {
    if (selectedIds.length === 0) return;
    const selectedSet = new Set(selectedIds);
    const selectedItems = pageObjects.filter((item) => selectedSet.has(item.id));
    const rest = pageObjects.filter((item) => !selectedSet.has(item.id));
    let next: EditorObject[] = [];
    if (action === 'front') next = [...rest, ...selectedItems];
    else if (action === 'back') next = [...selectedItems, ...rest];
    else if (action === 'forward') {
      next = [...pageObjects];
      for (let index = next.length - 2; index >= 0; index -= 1) {
        if (selectedSet.has(next[index].id) && !selectedSet.has(next[index + 1].id)) {
          [next[index], next[index + 1]] = [next[index + 1], next[index]];
        }
      }
    } else {
      next = [...pageObjects];
      for (let index = 1; index < next.length; index += 1) {
        if (selectedSet.has(next[index].id) && !selectedSet.has(next[index - 1].id)) {
          [next[index], next[index - 1]] = [next[index - 1], next[index]];
        }
      }
    }
    commit({ ...pages, [pageNumber]: next });
  };

  const copySelected = useCallback(() => {
    if (selectedObjects.length === 0) return;
    clipboard.current = structuredClone(selectedObjects);
    toast.success(t('editor.copied'));
  }, [selectedObjects, t, toast]);

  const pasteClipboard = useCallback(() => {
    if (clipboard.current.length === 0) return;
    const groupMap = new Map<string, string>();
    const copies = clipboard.current.map((item) => {
      let groupId = item.groupId;
      if (groupId) {
        if (!groupMap.has(groupId)) groupMap.set(groupId, uid());
        groupId = groupMap.get(groupId);
      }
      return {
        ...structuredClone(item),
        id: uid(),
        groupId,
        x: clamp(item.x + 0.02, 0, Math.max(0, 1 - item.w)),
        y: clamp(item.y + 0.02, 0, Math.max(0, 1 - item.h)),
      };
    });
    commit({ ...pages, [pageNumber]: [...pageObjects, ...copies] });
    setSelectedIds(copies.map((item) => item.id));
  }, [pages, pageNumber, pageObjects, commit]);

  const setSelectedFlag = (patch: Partial<EditorObject>) => {
    if (selectedObjects.length === 0) return;
    updateObjects(
      selectedObjects.map((object) => ({ ...object, ...patch })),
      true,
    );
  };

  const addStamp = (label: string) => {
    addObject({
      id: uid(),
      type: 'text',
      x: 0.62,
      y: 0.08,
      w: 0.3,
      h: 0.09,
      text: label,
      fontSize: 22,
      fontFamily: 'sans',
      bold: true,
      color: '#b91c1c',
      align: 'center',
      rotation: -8,
      opacity: 0.85,
      background: '#ffffff',
      borderColor: '#b91c1c',
      borderWidth: 2,
    });
  };

  const addObject = useCallback(
    (object: EditorObject) => {
      commit({ ...pages, [pageNumber]: [...pageObjects, object] });
      setSelectedId(object.id);
    },
    [pages, pageObjects, pageNumber, commit],
  );

  const deleteSelected = useCallback(() => {
    if (selectedIds.length === 0) return;
    const remove = new Set(selectedIds);
    commit({
      ...pages,
      [pageNumber]: pageObjects.filter((item) => !remove.has(item.id)),
    });
    setSelectedIds([]);
  }, [pages, pageNumber, pageObjects, selectedIds, commit]);

  const duplicateSelected = useCallback(() => {
    if (selectedObjects.length === 0) return;
    const groupMap = new Map<string, string>();
    const copies = selectedObjects.map((object) => {
      let groupId = object.groupId;
      if (groupId) {
        if (!groupMap.has(groupId)) groupMap.set(groupId, uid());
        groupId = groupMap.get(groupId);
      }
      return {
        ...structuredClone(object),
        id: uid(),
        groupId,
        x: clamp(object.x + 0.025, 0, Math.max(0, 1 - object.w)),
        y: clamp(object.y + 0.025, 0, Math.max(0, 1 - object.h)),
      };
    });
    commit({ ...pages, [pageNumber]: [...pageObjects, ...copies] });
    setSelectedIds(copies.map((item) => item.id));
  }, [selectedObjects, pages, pageNumber, pageObjects, commit]);

  const undo = () => {
    if (history.length === 0) return;
    const previous = history[history.length - 1];
    setHistory(history.slice(0, -1));
    setFuture([clonePages(pages), ...future]);
    setPages(previous);
    setSelectedId(null);
  };

  const redo = () => {
    if (future.length === 0) return;
    const next = future[0];
    setFuture(future.slice(1));
    setHistory([...history, clonePages(pages)]);
    setPages(next);
    setSelectedId(null);
  };

  useEffect(() => {
    const handler = (event: KeyboardEvent) => {
      const target = event.target as HTMLElement;
      if (
        target.tagName === 'INPUT' ||
        target.tagName === 'TEXTAREA' ||
        target.tagName === 'SELECT' ||
        target.isContentEditable
      )
        return;
      const modifier = event.ctrlKey || event.metaKey;
      if (modifier && event.key.toLowerCase() === 'z') {
        event.preventDefault();
        if (event.shiftKey) redo();
        else undo();
      } else if (modifier && event.key.toLowerCase() === 'y') {
        event.preventDefault();
        redo();
      } else if (modifier && event.key.toLowerCase() === 'a') {
        event.preventDefault();
        setSelectedIds(pageObjects.filter((item) => !item.hidden).map((item) => item.id));
      } else if (modifier && event.key.toLowerCase() === 'c') {
        event.preventDefault();
        copySelected();
      } else if (modifier && event.key.toLowerCase() === 'v') {
        event.preventDefault();
        pasteClipboard();
      } else if (modifier && event.key.toLowerCase() === 'd') {
        event.preventDefault();
        duplicateSelected();
      } else if (modifier && event.key.toLowerCase() === 'g') {
        event.preventDefault();
        if (event.shiftKey) ungroupSelected();
        else groupSelected();
      } else if (event.key === 'Delete' || event.key === 'Backspace') {
        if (selectedIds.length > 0) {
          event.preventDefault();
          deleteSelected();
        }
      } else if (
        selectedObjects.length > 0 &&
        ['ArrowLeft', 'ArrowRight', 'ArrowUp', 'ArrowDown'].includes(event.key)
      ) {
        event.preventDefault();
        const amount = event.shiftKey ? 0.02 : 0.005;
        const dx = event.key === 'ArrowLeft' ? -amount : event.key === 'ArrowRight' ? amount : 0;
        const dy = event.key === 'ArrowUp' ? -amount : event.key === 'ArrowDown' ? amount : 0;
        updateObjects(
          selectedObjects
            .filter((object) => !object.locked)
            .map((object) => translateObject(object, dx, dy)),
          true,
        );
      } else if (event.key === 'Escape') {
        setSelectedIds([]);
        setTool('select');
        setSelectionBox(null);
      } else if (event.key === 'v') setTool('select');
      else if (event.key === 't') setTool('text');
      else if (event.key === 'r') setTool('rect');
    };
    window.addEventListener('keydown', handler);
    return () => window.removeEventListener('keydown', handler);
  });

  const pointerPosition = (event: ReactPointerEvent) => {
    const rect = pageRef.current?.getBoundingClientRect();
    if (!rect) return { x: 0, y: 0 };
    return {
      x: clamp((event.clientX - rect.left) / rect.width, 0, 1),
      y: clamp((event.clientY - rect.top) / rect.height, 0, 1),
    };
  };

  const onPagePointerDown = (event: ReactPointerEvent<HTMLDivElement>) => {
    if (event.target !== event.currentTarget) return;
    const point = pointerPosition(event);
    if (tool === 'select') {
      setSelectedIds([]);
      const box = { x: point.x, y: point.y, w: 0, h: 0 };
      setSelectionBox(box);
      drag.current = {
        mode: 'select',
        pointerId: event.pointerId,
        start: point,
        snapshot: clonePages(pages),
      };
      event.currentTarget.setPointerCapture(event.pointerId);
      return;
    }
    if (tool === 'text') {
      addObject({
        id: uid(),
        type: 'text',
        x: clamp(point.x - 0.05, 0, 0.9),
        y: clamp(point.y - 0.02, 0, 0.9),
        w: 0.35,
        h: 0.09,
        text: t('editor.newText'),
        fontSize: 16,
        fontFamily: 'sans',
        color: '#111111',
        align: 'left',
        opacity: 1,
      });
      setTool('select');
      return;
    }
    if (tool === 'image') {
      imageInput?.click();
      return;
    }
    if (tool === 'signature') {
      setSignatureOpen(true);
      return;
    }
    const base: EditorObject = {
      id: uid(),
      type: tool === 'highlight' ? 'highlight' : tool,
      x: point.x,
      y: point.y,
      w: 0.001,
      h: 0.001,
      opacity: tool === 'highlight' ? 0.4 : 1,
      color: tool === 'highlight' ? '#fde68a' : tool === 'ink' ? '#0f766e' : '#0f766e',
      strokeColor: '#0f766e',
      strokeWidth: 2,
      fill: tool === 'highlight',
      stroke: tool !== 'highlight' && tool !== 'ink',
      points: tool === 'ink' ? [[point.x, point.y]] : undefined,
      x2: tool === 'line' ? point.x : undefined,
      y2: tool === 'line' ? point.y : undefined,
    };
    addObject(base);
    drag.current = {
      mode: tool === 'ink' ? 'ink' : 'draw',
      pointerId: event.pointerId,
      start: point,
      initial: base,
      objectId: base.id,
      snapshot: clonePages(pages),
    };
    event.currentTarget.setPointerCapture(event.pointerId);
  };

  const onObjectPointerDown = (
    event: ReactPointerEvent<HTMLDivElement>,
    object: EditorObject,
  ) => {
    event.stopPropagation();
    const additive = event.shiftKey || event.ctrlKey || event.metaKey;
    selectObject(object, additive);
    if (tool !== 'select' || object.locked) return;
    const currentSelection = additive
      ? [...new Set([...selectedIds, ...(object.groupId
          ? pageObjects.filter((item) => item.groupId === object.groupId).map((item) => item.id)
          : [object.id])])]
      : object.groupId
        ? pageObjects.filter((item) => item.groupId === object.groupId).map((item) => item.id)
        : selectedIds.includes(object.id)
          ? selectedIds
          : [object.id];
    const movable = pageObjects.filter(
      (item) => currentSelection.includes(item.id) && !item.locked,
    );
    const point = pointerPosition(event);
    drag.current = {
      mode: 'move',
      pointerId: event.pointerId,
      start: point,
      initial: object,
      initialObjects: movable,
      objectId: object.id,
      snapshot: clonePages(pages),
    };
    event.currentTarget.setPointerCapture(event.pointerId);
  };

  const translateObject = (object: EditorObject, dx: number, dy: number): EditorObject => {
    if (object.type === 'line') {
      const x2 = object.x2 ?? object.x + object.w;
      const y2 = object.y2 ?? object.y + object.h;
      return {
        ...object,
        x: clamp(object.x + dx, 0, 1),
        y: clamp(object.y + dy, 0, 1),
        x2: clamp(x2 + dx, 0, 1),
        y2: clamp(y2 + dy, 0, 1),
      };
    }
    if (object.type === 'ink' && object.points) {
      return {
        ...object,
        points: object.points.map(([x, y]) => [
          clamp(x + dx, 0, 1),
          clamp(y + dy, 0, 1),
        ] as [number, number]),
      };
    }
    return {
      ...object,
      x: clamp(object.x + dx, 0, 1 - object.w),
      y: clamp(object.y + dy, 0, 1 - object.h),
    };
  };

  const onPointerMove = (event: ReactPointerEvent<HTMLDivElement>) => {
    const state = drag.current;
    if (!state) return;
    const point = pointerPosition(event);
    if (state.mode === 'select') {
      setSelectionBox({
        x: Math.min(state.start.x, point.x),
        y: Math.min(state.start.y, point.y),
        w: Math.abs(point.x - state.start.x),
        h: Math.abs(point.y - state.start.y),
      });
      return;
    }
    if (!state.initial) return;
    const object = state.initial;
    if (state.mode === 'move') {
      const dx = point.x - state.start.x;
      const dy = point.y - state.start.y;
      const objects = (state.initialObjects?.length
        ? state.initialObjects
        : [object]
      ).filter((item) => !item.locked);
      updateObjects(
        objects.map((item) => translateObject(item, dx, dy)),
        false,
      );
    } else if (state.mode === 'resize') {
      const dx = point.x - state.start.x;
      const dy = point.y - state.start.y;
      const initialObjects = (state.initialObjects ?? [object]).filter((item) => !item.locked);
      if (initialObjects.length > 1) {
        const boxes = initialObjects.map(boundingBox);
        const minX = Math.min(...boxes.map((box) => box.x));
        const minY = Math.min(...boxes.map((box) => box.y));
        const maxX = Math.max(...boxes.map((box) => box.x + box.w));
        const maxY = Math.max(...boxes.map((box) => box.y + box.h));
        const width = Math.max(0.05, maxX - minX + dx);
        const height = Math.max(0.05, maxY - minY + dy);
        const sx = width / Math.max(0.05, maxX - minX);
        const sy = height / Math.max(0.05, maxY - minY);
        updateObjects(
          initialObjects.map((item) => ({
            ...item,
            x: minX + (item.x - minX) * sx,
            y: minY + (item.y - minY) * sy,
            w: Math.max(0.01, item.w * sx),
            h: Math.max(0.01, item.h * sy),
            x2: item.x2 !== undefined ? minX + (item.x2 - minX) * sx : undefined,
            y2: item.y2 !== undefined ? minY + (item.y2 - minY) * sy : undefined,
            points: item.points?.map(([px, py]) => [
              clamp(minX + (px - minX) * sx, 0, 1),
              clamp(minY + (py - minY) * sy, 0, 1),
            ] as [number, number]),
          })),
          false,
        );
      } else if (initialObjects.length === 1) {
        let nextW = clamp(object.w + dx, 0.02, 1 - object.x);
        let nextH = clamp(object.h + dy, 0.02, 1 - object.y);
        if (object.aspectLocked && object.h > 0) {
          const ratio = object.w / object.h;
          nextH = clamp(nextW / ratio, 0.02, 1 - object.y);
          nextW = nextH * ratio;
        }
        updateObject({ ...object, w: nextW, h: nextH }, false);
      }
    } else if (state.mode === 'draw') {
      if (object.type === 'line') {
        updateObject({ ...object, x2: point.x, y2: point.y }, false);
      } else {
        const x = Math.min(object.x, point.x);
        const y = Math.min(object.y, point.y);
        updateObject(
          {
            ...object,
            x,
            y,
            w: Math.max(0.005, Math.abs(point.x - object.x)),
            h: Math.max(0.005, Math.abs(point.y - object.y)),
          },
          false,
        );
      }
    } else if (state.mode === 'ink') {
      const currentPoints = object.points ?? [[state.start.x, state.start.y]];
      const last = currentPoints[currentPoints.length - 1];
      const dist = last ? Math.hypot(point.x - last[0], point.y - last[1]) : 1;
      if (dist >= 0.0015) {
        const nextPoints: Array<[number, number]> = [...currentPoints, [point.x, point.y]];
        state.initial = { ...object, points: nextPoints };
        updateObject(state.initial, false);
      }
    }
  };

  const onPointerUp = () => {
    const state = drag.current;
    if (!state) return;
    drag.current = null;
    if (state.mode === 'select' && selectionBox) {
      const box = selectionBox;
      if (box.w > 0.005 && box.h > 0.005) {
        setSelectedIds(
          pageObjects
            .filter((item) => !item.hidden)
            .filter((item) => {
              const bounds = boundingBox(item);
              return (
                bounds.x < box.x + box.w &&
                bounds.x + bounds.w > box.x &&
                bounds.y < box.y + box.h &&
                bounds.y + bounds.h > box.y
              );
            })
            .map((item) => item.id),
        );
      }
      setSelectionBox(null);
      return;
    }
    if (state.snapshot) {
      setHistory((current) => [...current.slice(-49), state.snapshot]);
      setFuture([]);
    }
    if (state.mode === 'draw' || state.mode === 'ink') setTool('select');
  };

  const addImageObject = async (file: File) => {
    if (!ALLOWED_IMAGE_MIMES.has(file.type)) {
      toast.error(t('common.error'), 'Only PNG, JPEG, and WebP images are supported.');
      return;
    }
    if (file.size > IMAGE_LIMIT) {
      toast.error(t('editor.imageTooLarge'));
      return;
    }
    try {
      const dataUrl = await fileToDataUrl(file);
      if (!isSafeImageDataUrl(dataUrl)) {
        toast.error(t('common.error'), 'Invalid image data.');
        return;
      }
      const image = new Image();
      image.onerror = () => {
        toast.error(t('common.error'), 'Could not decode image.');
      };
      image.onload = () => {
        if (!image.width || !image.height || image.width > 12000 || image.height > 12000) {
          toast.error(t('common.error'), 'Image dimensions are out of range.');
          return;
        }
        const ratio = image.width / Math.max(1, image.height);
        const width = 0.32;
        addObject({
          id: uid(),
          type: 'image',
          x: 0.1,
          y: 0.1,
          w: width,
          h: Math.min(0.6, width / ratio),
          dataUrl,
          opacity: 1,
        });
        setTool('select');
      };
      image.src = dataUrl;
    } catch {
      toast.error(t('common.error'), 'Could not read image file.');
    }
  };

  const save = async (confirmSignatures = false) => {
    if (!doc) return;
    if (!confirmSignatures && (doc.analysis.signatures?.length ?? 0) > 0) {
      setSignatureWarning(true);
      return;
    }
    setSaving(true);
    try {
      const overlay: Record<string, EditorObject[]> = {};
      for (const [page, objects] of Object.entries(pages)) {
        const visible = objects.filter((object) => !object.hidden);
        if (visible.length > 0) overlay[page] = visible;
      }
      if (Object.keys(overlay).length === 0) {
        toast.error(t('editor.noObjects'));
        setSaving(false);
        return;
      }
      const response = await api<{ job: Job }>('/jobs', {
        method: 'POST',
        json: {
          kind: 'editor_export',
          document_ids: [doc.id],
          confirm_signatures: confirmSignatures,
          params: {
            overlay: { pages: overlay },
            name: doc.name.replace(/\.pdf$/i, '') + '-edited.pdf',
          },
        },
      });
      toast.success(t('editor.saved'));
      navigate(`/app/jobs/${response.job.id}`);
    } catch (reason) {
      toast.error(t('common.error'), errorMessage(t, reason));
    } finally {
      setSaving(false);
      setSignatureWarning(false);
    }
  };

  if (loading) {
    return (
      <div className="flex min-h-96 items-center justify-center">
        <Spinner className="size-6" />
      </div>
    );
  }

  if (error || !doc || !pdf) {
    return (
      <Alert tone="danger" title={t('common.error')}>
        {error || t('viewer.error')}
        <Link to="/app/library" className="ml-2 font-medium text-accent">
          {t('viewer.backToLibrary')}
        </Link>
      </Alert>
    );
  }

  const tools: Array<{ value: Tool; icon: typeof Type; label: string }> = [
    { value: 'select', icon: Move, label: t('editor.select') },
    { value: 'text', icon: Type, label: t('editor.text') },
    { value: 'image', icon: ImagePlus, label: t('editor.image') },
    { value: 'rect', icon: Square, label: t('editor.rect') },
    { value: 'ellipse', icon: Circle, label: t('editor.ellipse') },
    { value: 'line', icon: Minus, label: t('editor.line') },
    { value: 'highlight', icon: Highlighter, label: t('editor.highlight') },
    { value: 'ink', icon: PenLine, label: t('editor.ink') },
    { value: 'signature', icon: PenLine, label: t('editor.signature') },
  ];

  const primary = selected as EditorObject;
  return (
    <div className="space-y-3">
      {/* The toolbar must not reflow while drawing: the title truncates within a
          fixed basis and the save status has a fixed width, so neither a long
          file name nor the "unsaved" state can move the page under the pointer. */}
      <div className="flex flex-wrap items-center justify-between gap-2">
        <div className="flex min-w-0 flex-1 basis-64 items-center gap-2">
          <Link
            to={`/app/documents/${doc.id}`}
            className="inline-flex items-center gap-1.5 text-xs text-muted hover:text-ink"
          >
            <ArrowLeft className="size-3.5" />
            {t('common.back')}
          </Link>
          <h1 className="min-w-0 truncate font-serif text-lg font-semibold" title={doc.name}>
            {doc.name}
          </h1>
          <span className="shrink-0 whitespace-nowrap text-xs text-muted">{t('editor.title')}</span>
        </div>
        <div className="flex flex-wrap items-center gap-1">
          <Button variant="ghost" size="icon" onClick={undo} disabled={history.length === 0} aria-label={t('editor.undo')}>
            <Undo2 className="size-4" />
          </Button>
          <Button variant="ghost" size="icon" onClick={redo} disabled={future.length === 0} aria-label={t('editor.redo')}>
            <Redo2 className="size-4" />
          </Button>
          <div className="mx-1 h-5 w-px bg-line" />
          <Button
            variant="ghost"
            size="icon"
            onClick={() => {
              setFitWidth(false);
              setZoom((value) => Math.max(0.3, value - 0.15));
            }}
            aria-label={t('viewer.zoomOut')}
          >
            <ZoomOut className="size-4" />
          </Button>
          <span className="min-w-12 text-center text-[11px] text-muted">{Math.round(scale * 100)}%</span>
          <Button
            variant="ghost"
            size="icon"
            onClick={() => {
              setFitWidth(false);
              setZoom((value) => Math.min(4, value + 0.15));
            }}
            aria-label={t('viewer.zoomIn')}
          >
            <ZoomIn className="size-4" />
          </Button>
          <Button variant={fitWidth ? 'secondary' : 'ghost'} size="sm" onClick={() => setFitWidth(true)}>
            {t('editor.fitWidth')}
          </Button>
          <span className="hidden w-32 truncate px-2 text-right text-[10px] text-muted md:inline-block">
            {dirty
              ? t('editor.unsaved')
              : lastSaved
                ? t('editor.savedAt', {
                    time: new Date(lastSaved).toLocaleTimeString(
                      language === 'ro' ? 'ro-RO' : 'en-GB',
                      { hour: '2-digit', minute: '2-digit' },
                    ),
                  })
                : ''}
          </span>
          <Button
            variant="outline"
            onClick={() => void persistDraft(true)}
            loading={savingDraft}
            disabled={!draftReady || draftConflict}
          >
            <FileText className="size-4" />
            {t('editor.saveDraft')}
          </Button>
          <Button onClick={() => void save()} loading={saving} className="ml-1">
            <Save className="size-4" />
            {t('editor.save')}
          </Button>
        </div>
      </div>

      {(doc.analysis.signatures?.length ?? 0) > 0 && (
        <Alert tone="warning">{t('viewer.signatureWarning')}</Alert>
      )}
      <Alert tone="info">{t('editor.existingTextNote')}</Alert>
      {draftConflict && (
        <Alert
          tone="warning"
          title={t('editor.draftConflict')}
          action={
            <div className="flex flex-wrap gap-2">
              <Button variant="outline" size="sm" onClick={() => void reloadDraft()}>
                {t('editor.reloadDraft')}
              </Button>
              <Button size="sm" onClick={() => void saveAsCopy()}>
                {t('editor.saveAsCopy')}
              </Button>
            </div>
          }
        >
          <span />
        </Alert>
      )}

      <div className="grid min-h-[600px] gap-3 lg:grid-cols-[132px_1fr_280px]">
        <aside className="hidden max-h-[calc(100dvh-13rem)] overflow-y-auto rounded-xl border border-line bg-surface p-2 lg:block">
          <p className="px-1 pb-2 text-[10px] font-semibold uppercase tracking-wide text-muted">
            {t('viewer.thumbnails')}
          </p>
          <div className="space-y-2">
            {Array.from({ length: numPages }, (_, index) => (
              <EditorThumb
                key={index + 1}
                pdf={pdf}
                pageNumber={index + 1}
                active={pageNumber === index + 1}
                onClick={() => {
                  setPageNumber(index + 1);
                  setSelectedId(null);
                }}
              />
            ))}
          </div>
        </aside>

        <div className="min-w-0">
          <div className="mb-2 flex flex-wrap items-center gap-1 rounded-xl border border-line bg-surface p-1.5">
            {tools.map((item) => (
              <Button
                key={item.value}
                variant={tool === item.value ? 'secondary' : 'ghost'}
                size="sm"
                onClick={() => {
                  setTool(item.value);
                  if (item.value === 'image') imageInput?.click();
                }}
                aria-pressed={tool === item.value}
                title={item.label}
              >
                <item.icon className="size-4" />
                <span className="hidden xl:inline">{item.label}</span>
              </Button>
            ))}
            <div className="mx-1 h-5 w-px bg-line" />
            <Button variant="ghost" size="sm" onClick={groupSelected} disabled={selectedIds.length < 2} title={t('editor.group')}>
              <Group className="size-4" />
            </Button>
            <Button variant="ghost" size="sm" onClick={ungroupSelected} disabled={selectedIds.length === 0} title={t('editor.ungroup')}>
              <Ungroup className="size-4" />
            </Button>
            <Button variant="ghost" size="icon" onClick={() => alignSelected('left')} disabled={selectedObjects.length < 2} aria-label={t('editor.alignLeft')}>
              <AlignLeft className="size-4" />
            </Button>
            <Button variant="ghost" size="icon" onClick={() => alignSelected('right')} disabled={selectedObjects.length < 2} aria-label={t('editor.alignRight')}>
              <AlignRight className="size-4" />
            </Button>
            <Button variant="ghost" size="icon" onClick={() => alignSelected('top')} disabled={selectedObjects.length < 2} aria-label={t('editor.alignTop')}>
              <AlignStartVertical className="size-4" />
            </Button>
            <Button variant="ghost" size="icon" onClick={() => alignSelected('bottom')} disabled={selectedObjects.length < 2} aria-label={t('editor.alignBottom')}>
              <AlignEndVertical className="size-4" />
            </Button>
            <Button variant="ghost" size="icon" onClick={() => alignSelected('hcenter')} disabled={selectedObjects.length < 2} aria-label={t('editor.alignHCenter')}>
              <AlignCenterHorizontal className="size-4" />
            </Button>
            <Button variant="ghost" size="icon" onClick={() => alignSelected('vcenter')} disabled={selectedObjects.length < 2} aria-label={t('editor.alignVCenter')}>
              <AlignCenterVertical className="size-4" />
            </Button>
            <Button variant="ghost" size="sm" onClick={() => distributeSelected('h')} disabled={selectedObjects.length < 3} title={t('editor.distributeH')}>
              ↔
            </Button>
            <Button variant="ghost" size="sm" onClick={() => distributeSelected('v')} disabled={selectedObjects.length < 3} title={t('editor.distributeV')}>
              ↕
            </Button>
            <Button variant="ghost" size="icon" onClick={() => reorderSelected('front')} disabled={selectedIds.length === 0} aria-label={t('editor.bringFront')}>
              <BringToFront className="size-4" />
            </Button>
            <Button variant="ghost" size="icon" onClick={() => reorderSelected('back')} disabled={selectedIds.length === 0} aria-label={t('editor.sendBack')}>
              <SendToBack className="size-4" />
            </Button>
            <Button variant="ghost" size="icon" onClick={() => reorderSelected('forward')} disabled={selectedIds.length === 0} aria-label={t('editor.forward')}>
              <ArrowUp className="size-4" />
            </Button>
            <Button variant="ghost" size="icon" onClick={() => reorderSelected('backward')} disabled={selectedIds.length === 0} aria-label={t('editor.backward')}>
              <ArrowDown className="size-4" />
            </Button>
            <Select
              className="h-8 w-28 text-xs"
              value=""
              onChange={(event) => {
                if (event.target.value) addStamp(event.target.value);
                event.target.value = '';
              }}
              aria-label={t('editor.stamp')}
            >
              <option value="">{t('editor.stamp')}</option>
              {['DRAFT', 'CONFIDENTIAL', 'APPROVED', 'REVIEWED', 'COPY', 'FINAL', 'PAID', 'RECEIVED'].map((label) => (
                <option key={label} value={label}>{label}</option>
              ))}
            </Select>
            <div className="mx-1 h-5 w-px bg-line" />
            <div className="flex items-center gap-1">
              <Button
                variant="ghost"
                size="icon"
                className="size-8"
                disabled={pageNumber <= 1}
                aria-label={t('viewer.previousPage')}
                onClick={() => {
                  setPageNumber((v) => Math.max(1, v - 1));
                  setSelectedId(null);
                }}
              >
                <ChevronLeft className="size-4" />
              </Button>
              <Input
                type="number"
                min={1}
                max={Math.max(1, numPages)}
                value={pageNumber}
                onChange={(event) => {
                  const next = Number(event.target.value);
                  if (Number.isFinite(next) && next >= 1 && next <= numPages) {
                    setPageNumber(Math.round(next));
                    setSelectedId(null);
                  }
                }}
                aria-label={t('viewer.goToPage')}
                className="h-8 w-12 px-1 text-center text-xs"
              />
              <span className="text-[11px] text-muted">/ {numPages}</span>
              <Button
                variant="ghost"
                size="icon"
                className="size-8"
                disabled={pageNumber >= numPages}
                aria-label={t('viewer.nextPage')}
                onClick={() => {
                  setPageNumber((v) => Math.min(numPages, v + 1));
                  setSelectedId(null);
                }}
              >
                <ChevronRight className="size-4" />
              </Button>
            </div>
            <input
              ref={setImageInput}
              type="file"
              accept="image/png,image/jpeg,image/webp"
              className="hidden"
              onChange={(event) => {
                const file = event.target.files?.[0];
                if (file) void addImageObject(file);
                event.target.value = '';
              }}
            />
          </div>

          <div
            ref={scrollRef}
            role="region"
            aria-label={t('editor.pagePreview')}
            tabIndex={0}
            className="flex max-h-[calc(100dvh-16rem)] min-h-[500px] items-start justify-center overflow-auto rounded-xl border border-line bg-surface-2/50 p-4"
          >
            <div
              ref={pageRef}
              className="relative shrink-0 touch-none bg-white shadow-xl"
              style={{ width: `${pageSize.width}px`, height: `${pageSize.height}px` }}
              onPointerDown={onPagePointerDown}
              onPointerMove={onPointerMove}
              onPointerUp={onPointerUp}
              onPointerCancel={onPointerUp}
              role="application"
              aria-label={t('editor.canvasHint')}
            >
              <canvas ref={canvasRef} className="pointer-events-none block" aria-hidden="true" />
              {selectionBox && (
                <div
                  className="pointer-events-none absolute z-10 border border-accent bg-accent/10"
                  style={{
                    left: `${selectionBox.x * 100}%`,
                    top: `${selectionBox.y * 100}%`,
                    width: `${selectionBox.w * 100}%`,
                    height: `${selectionBox.h * 100}%`,
                  }}
                />
              )}
              {pageObjects.filter((object) => !object.hidden).map((object) => {
                const box = boundingBox(object);
                const isSelected = selectedIds.includes(object.id);
                if (object.type === 'line' || object.type === 'ink') {
                  const points =
                    object.type === 'ink'
                      ? (object.points ?? [])
                          .map(([px, py]) => {
                            const lx = ((px - box.x) / Math.max(0.001, box.w)) * 1000;
                            const ly = ((py - box.y) / Math.max(0.001, box.h)) * 1000;
                            return `${lx},${ly}`;
                          })
                          .join(' ')
                      : '';
                  return (
                    <div
                      key={object.id}
                      className={cn('absolute z-[2] cursor-move', isSelected && 'ring-1 ring-accent')}
                      style={{
                        left: `${box.x * 100}%`,
                        top: `${box.y * 100}%`,
                        width: `${Math.max(0.01, box.w) * 100}%`,
                        height: `${Math.max(0.01, box.h) * 100}%`,
                        transform: object.rotation ? `rotate(${object.rotation}deg)` : undefined,
                        transformOrigin: 'center center',
                        opacity: object.opacity ?? 1,
                      }}
                      onPointerDown={(event) => onObjectPointerDown(event, object)}
                      data-object-id={object.id}
                      aria-label={`${object.type} object`}
                    >
                      <svg viewBox="0 0 1000 1000" preserveAspectRatio="none" className="size-full overflow-visible">
                        {object.type === 'line' ? (
                          <line
                            x1={((object.x - box.x) / Math.max(0.001, box.w)) * 1000}
                            y1={((object.y - box.y) / Math.max(0.001, box.h)) * 1000}
                            x2={(((object.x2 ?? 0) - box.x) / Math.max(0.001, box.w)) * 1000}
                            y2={(((object.y2 ?? 0) - box.y) / Math.max(0.001, box.h)) * 1000}
                            stroke={object.color}
                            strokeWidth={object.strokeWidth ?? 2}
                            vectorEffect="non-scaling-stroke"
                          />
                        ) : (
                          <polyline
                            points={points}
                            fill="none"
                            stroke={object.color}
                            strokeWidth={object.strokeWidth ?? 2}
                            vectorEffect="non-scaling-stroke"
                          />
                        )}
                      </svg>
                    </div>
                  );
                }
                return (
                  <div
                    key={object.id}
                    className={cn(
                      'absolute z-[2] cursor-move overflow-hidden',
                      isSelected && 'ring-2 ring-accent ring-offset-1',
                      object.type === 'text' && 'whitespace-pre-wrap',
                    )}
                    style={{
                      left: `${object.x * 100}%`,
                      top: `${object.y * 100}%`,
                      width: `${object.w * 100}%`,
                      height: `${object.h * 100}%`,
                      opacity: object.opacity ?? 1,
                      color: object.color ?? '#111111',
                      transform: object.rotation ? `rotate(${object.rotation}deg)` : undefined,
                      transformOrigin: 'center center',
                      backgroundColor:
                        object.type === 'highlight'
                          ? object.color ?? '#fde68a'
                          : object.background
                            ? object.background
                            : object.fill && (object.type === 'rect' || object.type === 'ellipse')
                              ? object.color ?? '#0f766e'
                              : undefined,
                      border:
                        (object.type === 'rect' && object.stroke) || object.borderColor
                          ? `${Math.max(1, (object.borderWidth ?? object.strokeWidth ?? 2) * scale)}px solid ${object.borderColor ?? object.strokeColor ?? object.color}`
                          : undefined,
                      borderRadius: object.type === 'ellipse' ? '50%' : undefined,
                      outline:
                        object.type === 'rect' && object.stroke && object.fill
                          ? `${Math.max(1, (object.strokeWidth ?? 2) * scale)}px solid ${object.strokeColor ?? object.color}`
                          : undefined,
                      fontSize:
                        object.type === 'text' ? `${(object.fontSize ?? 14) * scale}px` : undefined,
                      fontFamily:
                        object.fontFamily === 'serif'
                          ? 'Georgia, serif'
                          : object.fontFamily === 'mono'
                            ? 'ui-monospace, monospace'
                            : 'system-ui, sans-serif',
                      fontWeight: object.bold ? 700 : 400,
                      fontStyle: object.italic ? 'italic' : 'normal',
                      textDecoration: object.underline ? 'underline' : undefined,
                      lineHeight: object.lineHeight ?? 1.25,
                      textAlign: object.align ?? 'left',
                    }}
                    onPointerDown={(event) => onObjectPointerDown(event, object)}
                    onDoubleClick={(event) => {
                      if (object.type === 'text' && !object.locked) {
                        event.stopPropagation();
                        setEditingTextId(object.id);
                      }
                    }}
                    data-object-id={object.id}
                    aria-label={`${object.type} object`}
                  >
                    {object.type === 'text' && (
                      editingTextId === object.id ? (
                        <textarea
                          autoFocus
                          value={object.text ?? ''}
                          onPointerDown={(event) => event.stopPropagation()}
                          onChange={(event) => {
                            const now = Date.now();
                            const shouldRecord = now - lastTextUndoAt.current > 800;
                            if (shouldRecord) lastTextUndoAt.current = now;
                            updateObject({ ...object, text: event.target.value }, shouldRecord);
                          }}
                          onBlur={() => setEditingTextId(null)}
                          onKeyDown={(event) => {
                            event.stopPropagation();
                            if (event.key === 'Escape') setEditingTextId(null);
                          }}
                          className="size-full resize-none bg-transparent outline-none"
                          style={{
                            color: 'inherit',
                            font: 'inherit',
                            lineHeight: 'inherit',
                            textAlign: 'inherit',
                          }}
                        />
                      ) : (
                        object.text
                      )
                    )}
                    {object.type === 'image' && isSafeImageDataUrl(object.dataUrl) && (
                      <img
                        src={object.dataUrl}
                        alt=""
                        className="size-full object-contain"
                        draggable={false}
                      />
                    )}
                    {isSelected && (
                      <span
                        className="absolute -bottom-1.5 -right-1.5 z-10 size-3 cursor-se-resize rounded-full border-2 border-white bg-accent shadow"
                        onPointerDown={(event) => {
                          event.stopPropagation();
                          const point = pointerPosition(event);
                          drag.current = {
                            mode: 'resize',
                            pointerId: event.pointerId,
                            start: point,
                            initial: object,
                            initialObjects: selectedObjects,
                            objectId: object.id,
                            snapshot: clonePages(pages),
                          };
                          (event.target as HTMLElement).setPointerCapture(event.pointerId);
                        }}
                      />
                    )}
                  </div>
                );
              })}
            </div>
          </div>
        </div>

        <aside className="rounded-xl border border-line bg-surface p-4">
          <h2 className="font-serif text-base font-semibold">{t('editor.properties')}</h2>
          {selectedObjects.length === 0 ? (
            <>
              <p className="mt-2 text-xs leading-relaxed text-muted">{t('editor.noSelection')}</p>
              <div className="mt-4 border-t border-line pt-3">
                <p className="text-[10px] font-semibold uppercase tracking-wide text-muted">
                  {t('editor.layers')}
                </p>
                {pageObjects.length === 0 ? (
                  <p className="mt-2 text-xs text-muted">{t('editor.noObjects')}</p>
                ) : (
                  <ul className="mt-2 space-y-1">
                    {pageObjects.map((object) => (
                      <li key={object.id} className="flex items-center gap-1 rounded-md px-1 py-0.5 hover:bg-surface-2">
                        <button
                          type="button"
                          onClick={() => setSelectedId(object.id)}
                          className="flex min-w-0 flex-1 items-center gap-2 px-1 py-1 text-left text-xs"
                        >
                          <span className={cn('size-2 shrink-0 rounded-full', object.hidden ? 'bg-line' : 'bg-accent/60')} />
                          <span className={cn('truncate', object.hidden && 'line-through opacity-60')}>
                            {object.type === 'text'
                              ? object.text?.slice(0, 24) || t('editor.text')
                              : t(`editor.${object.type === 'highlight' ? 'highlight' : object.type}`)}
                          </span>
                        </button>
                        <button
                          type="button"
                          aria-label={t('editor.hidden')}
                          onClick={() => updateObject({ ...object, hidden: !object.hidden }, true)}
                          className="rounded p-1 text-muted hover:text-ink"
                        >
                          {object.hidden ? <EyeOff className="size-3.5" /> : <Eye className="size-3.5" />}
                        </button>
                        <button
                          type="button"
                          aria-label={object.locked ? t('editor.unlock') : t('editor.lock')}
                          onClick={() => updateObject({ ...object, locked: !object.locked }, true)}
                          className="rounded p-1 text-muted hover:text-ink"
                        >
                          {object.locked ? <Lock className="size-3.5" /> : <Unlock className="size-3.5" />}
                        </button>
                      </li>
                    ))}
                  </ul>
                )}
              </div>
            </>
          ) : selectedObjects.length > 1 ? (
            <div className="mt-3 space-y-3">
              <p className="text-xs font-medium">
                {selectedObjects.length} {t('editor.objectsSelected')}
              </p>
              <div className="grid grid-cols-2 gap-2">
                <Button variant="outline" size="sm" onClick={groupSelected}>
                  <Group className="size-3.5" /> {t('editor.group')}
                </Button>
                <Button variant="outline" size="sm" onClick={ungroupSelected}>
                  <Ungroup className="size-3.5" /> {t('editor.ungroup')}
                </Button>
              </div>
              <div>
                <p className="text-[10px] font-semibold uppercase tracking-wide text-muted">{t('editor.align')}</p>
                <div className="mt-1 grid grid-cols-3 gap-1">
                  <Button variant="ghost" size="sm" onClick={() => alignSelected('left')}>{t('editor.alignLeft')}</Button>
                  <Button variant="ghost" size="sm" onClick={() => alignSelected('hcenter')}>{t('editor.alignHCenter')}</Button>
                  <Button variant="ghost" size="sm" onClick={() => alignSelected('right')}>{t('editor.alignRight')}</Button>
                  <Button variant="ghost" size="sm" onClick={() => alignSelected('top')}>{t('editor.alignTop')}</Button>
                  <Button variant="ghost" size="sm" onClick={() => alignSelected('vcenter')}>{t('editor.alignVCenter')}</Button>
                  <Button variant="ghost" size="sm" onClick={() => alignSelected('bottom')}>{t('editor.alignBottom')}</Button>
                </div>
                <div className="mt-1 grid grid-cols-2 gap-1">
                  <Button variant="ghost" size="sm" onClick={() => distributeSelected('h')}>{t('editor.distributeH')}</Button>
                  <Button variant="ghost" size="sm" onClick={() => distributeSelected('v')}>{t('editor.distributeV')}</Button>
                </div>
              </div>
              <div>
                <p className="text-[10px] font-semibold uppercase tracking-wide text-muted">{t('editor.layers')}</p>
                <div className="mt-1 grid grid-cols-2 gap-1">
                  <Button variant="ghost" size="sm" onClick={() => reorderSelected('front')}>{t('editor.bringFront')}</Button>
                  <Button variant="ghost" size="sm" onClick={() => reorderSelected('back')}>{t('editor.sendBack')}</Button>
                  <Button variant="ghost" size="sm" onClick={() => reorderSelected('forward')}>{t('editor.forward')}</Button>
                  <Button variant="ghost" size="sm" onClick={() => reorderSelected('backward')}>{t('editor.backward')}</Button>
                </div>
              </div>
              <Field label={t('editor.opacity')}>
                <Input
                  type="range"
                  min={0.05}
                  max={1}
                  step={0.05}
                  value={selectedObjects[0]?.opacity ?? 1}
                  onChange={(event) =>
                    updateObjects(
                      selectedObjects.map((object) => ({
                        ...object,
                        opacity: Number(event.target.value),
                      })),
                      false,
                    )
                  }
                  onPointerUp={() => setSelectedFlag({ opacity: selectedObjects[0]?.opacity ?? 1 })}
                />
              </Field>
              <div className="grid grid-cols-2 gap-2">
                <Button variant="outline" size="sm" onClick={() => setSelectedFlag({ locked: true })}>
                  <Lock className="size-3.5" /> {t('editor.lock')}
                </Button>
                <Button variant="outline" size="sm" onClick={() => setSelectedFlag({ locked: false })}>
                  <Unlock className="size-3.5" /> {t('editor.unlock')}
                </Button>
              </div>
              <div className="grid grid-cols-2 gap-2">
                <Button variant="outline" size="sm" onClick={duplicateSelected}>
                  <Copy className="size-3.5" /> {t('editor.duplicate')}
                </Button>
                <Button variant="danger" size="sm" onClick={deleteSelected}>
                  <Trash2 className="size-3.5" /> {t('editor.delete')}
                </Button>
              </div>
              <p className="text-[10px] text-muted">{t('editor.groupHint')}</p>
            </div>
          ) : (
            <div className="mt-3 space-y-3">
              <div className="flex items-center justify-between gap-2">
                <p className="text-xs text-muted">
                  {t(`editor.${primary.type === 'highlight' ? 'highlight' : primary.type}`)}
                </p>
                <div className="flex items-center gap-1">
                  {primary.locked ? (
                    <Button variant="ghost" size="icon" aria-label={t('editor.unlock')} onClick={() => setSelectedFlag({ locked: false })}>
                      <Unlock className="size-4" />
                    </Button>
                  ) : (
                    <Button variant="ghost" size="icon" aria-label={t('editor.lock')} onClick={() => setSelectedFlag({ locked: true })}>
                      <Lock className="size-4" />
                    </Button>
                  )}
                  <Button variant="ghost" size="icon" aria-label={t('editor.hidden')} onClick={() => setSelectedFlag({ hidden: !primary.hidden })}>
                    {primary.hidden ? <EyeOff className="size-4" /> : <Eye className="size-4" />}
                  </Button>
                </div>
              </div>
              {primary.type === 'text' && (
                <>
                  <Field label={t('editor.textContent')}>
                    <Textarea
                      value={primary.text ?? ''}
                      onChange={(event) => {
                        const now = Date.now();
                        const shouldRecord = now - lastTextUndoAt.current > 800;
                        if (shouldRecord) lastTextUndoAt.current = now;
                        updateObject({ ...primary, text: event.target.value }, shouldRecord);
                      }}
                      rows={4}
                    />
                  </Field>
                  <div className="grid grid-cols-2 gap-2">
                    <Field label={t('editor.fontSize')}>
                      <Input
                        type="number"
                        min={6}
                        max={200}
                        value={primary.fontSize ?? 14}
                        onChange={(event) =>
                          updateObject(
                            { ...primary, fontSize: Number(event.target.value) || 14 },
                            true,
                          )
                        }
                      />
                    </Field>
                    <Field label={t('editor.fontFamily')}>
                      <Select
                        value={primary.fontFamily ?? 'sans'}
                        onChange={(event) =>
                          updateObject({ ...primary, fontFamily: event.target.value }, true)
                        }
                      >
                        <option value="sans">{t('editor.sans')}</option>
                        <option value="serif">{t('editor.serif')}</option>
                        <option value="mono">{t('editor.mono')}</option>
                      </Select>
                    </Field>
                  </div>
                  <div className="grid grid-cols-3 gap-1">
                    <Button
                      variant={primary.bold ? 'secondary' : 'outline'}
                      size="sm"
                      onClick={() => setSelectedFlag({ bold: !primary.bold })}
                    >
                      B
                    </Button>
                    <Button
                      variant={primary.italic ? 'secondary' : 'outline'}
                      size="sm"
                      onClick={() => setSelectedFlag({ italic: !primary.italic })}
                    >
                      I
                    </Button>
                    <Button
                      variant={primary.underline ? 'secondary' : 'outline'}
                      size="sm"
                      onClick={() => setSelectedFlag({ underline: !primary.underline })}
                    >
                      U
                    </Button>
                  </div>
                  <Field label={t('editor.lineHeight')}>
                    <Input
                      type="number"
                      min={0.8}
                      max={3}
                      step={0.1}
                      value={primary.lineHeight ?? 1.25}
                      onChange={(event) =>
                        updateObject(
                          {
                            ...primary,
                            lineHeight: Number(event.target.value) || 1.25,
                          },
                          true,
                        )
                      }
                    />
                  </Field>
                  <div className="grid grid-cols-2 gap-2">
                    <Field label={t('editor.background')}>
                      <div className="flex items-center gap-1">
                        <Input
                          type="color"
                          value={primary.background ?? '#ffffff'}
                          onChange={(event) =>
                            updateObject({ ...primary, background: event.target.value }, true)
                          }
                          className="p-1"
                        />
                        {primary.background && (
                          <Button
                            variant="ghost"
                            size="sm"
                            className="h-9 px-2 text-xs"
                            onClick={() => updateObject({ ...primary, background: undefined }, true)}
                            aria-label={t('common.remove')}
                          >
                            ×
                          </Button>
                        )}
                      </div>
                    </Field>
                    <Field label={t('editor.borderColor')}>
                      <div className="flex items-center gap-1">
                        <Input
                          type="color"
                          value={primary.borderColor ?? primary.color ?? '#111111'}
                          onChange={(event) =>
                            updateObject({ ...primary, borderColor: event.target.value }, true)
                          }
                          className="p-1"
                        />
                        {primary.borderColor && (
                          <Button
                            variant="ghost"
                            size="sm"
                            className="h-9 px-2 text-xs"
                            onClick={() => updateObject({ ...primary, borderColor: undefined }, true)}
                            aria-label={t('common.remove')}
                          >
                            ×
                          </Button>
                        )}
                      </div>
                    </Field>
                  </div>
                  <div className="grid grid-cols-2 gap-2">
                    <Field label={t('editor.color')}>
                      <Input
                        type="color"
                        value={primary.color ?? '#111111'}
                        onChange={(event) =>
                          updateObject({ ...primary, color: event.target.value }, true)
                        }
                        className="p-1"
                      />
                    </Field>
                    <Field label={t('editor.align')}>
                      <Select
                        value={primary.align ?? 'left'}
                        onChange={(event) =>
                          updateObject(
                            { ...primary, align: event.target.value as 'left' | 'center' | 'right' },
                            true,
                          )
                        }
                      >
                        <option value="left">{t('editor.left')}</option>
                        <option value="center">{t('editor.center')}</option>
                        <option value="right">{t('editor.right')}</option>
                      </Select>
                    </Field>
                  </div>
                  <div className="flex flex-wrap gap-1.5">
                    {COLOR_SWATCHES.map((swatch) => (
                      <button
                        key={swatch}
                        type="button"
                        onClick={() => updateObject({ ...primary, color: swatch }, true)}
                        className={cn(
                          'size-5 rounded-full border border-line',
                          primary.color === swatch && 'ring-2 ring-accent ring-offset-1',
                        )}
                        style={{ backgroundColor: swatch }}
                        aria-label={swatch}
                      />
                    ))}
                  </div>
                </>
              )}
              {(primary.type === 'rect' ||
                primary.type === 'ellipse' ||
                primary.type === 'highlight' ||
                primary.type === 'line' ||
                primary.type === 'ink') && (
                <>
                  <Field label={t('editor.color')}>
                    <Input
                      type="color"
                      value={primary.color ?? '#0f766e'}
                      onChange={(event) =>
                        updateObject({ ...primary, color: event.target.value }, true)
                      }
                      className="p-1"
                    />
                  </Field>
                  <Field label={t('editor.strokeWidth')}>
                    <Input
                      type="number"
                      min={1}
                      max={40}
                      value={primary.strokeWidth ?? 2}
                      onChange={(event) =>
                        updateObject(
                          { ...primary, strokeWidth: Number(event.target.value) || 2 },
                          true,
                        )
                      }
                    />
                  </Field>
                  {(primary.type === 'rect' || primary.type === 'ellipse') && (
                    <label className="flex items-center gap-2 text-xs">
                      <input
                        type="checkbox"
                        checked={Boolean(primary.fill)}
                        onChange={(event) =>
                          updateObject({ ...primary, fill: event.target.checked }, true)
                        }
                        className="size-4 accent-[var(--accent)]"
                      />
                      {t('editor.filled')}
                    </label>
                  )}
                </>
              )}
              <Field label={t('editor.opacity')}>
                <Input
                  type="range"
                  min={0.05}
                  max={1}
                  step={0.05}
                  value={primary.opacity ?? 1}
                  onChange={(event) =>
                    updateObject(
                      { ...primary, opacity: Number(event.target.value) },
                      false,
                    )
                  }
                  onPointerUp={() => updateObject(primary, true)}
                />
              </Field>
              <div className="grid grid-cols-2 gap-2">
                <Field label="W">
                  <Input
                    type="number"
                    step={0.01}
                    min={0}
                    max={1}
                    value={Number(primary.w.toFixed(2))}
                    onChange={(event) =>
                      updateObject(
                        { ...primary, w: clamp(Number(event.target.value), 0.02, 1) },
                        true,
                      )
                    }
                    disabled={primary.type === 'line' || primary.type === 'ink'}
                  />
                </Field>
                <Field label="H">
                  <Input
                    type="number"
                    step={0.01}
                    min={0}
                    max={1}
                    value={Number(primary.h.toFixed(2))}
                    onChange={(event) =>
                      updateObject(
                        { ...primary, h: clamp(Number(event.target.value), 0.02, 1) },
                        true,
                      )
                    }
                    disabled={primary.type === 'line' || primary.type === 'ink'}
                  />
                </Field>
              </div>
              <div className="grid grid-cols-2 gap-2">
                <Field label={t('editor.rotation')}>
                  <Input
                    type="number"
                    min={-180}
                    max={180}
                    step={1}
                    value={primary.rotation ?? 0}
                    onChange={(event) =>
                      updateObject(
                        { ...primary, rotation: Number(event.target.value) || 0 },
                        true,
                      )
                    }
                  />
                </Field>
                {(primary.type === 'image' ||
                  primary.type === 'rect' ||
                  primary.type === 'ellipse') && (
                  <label className="flex items-end gap-2 pb-2 text-xs">
                    <input
                      type="checkbox"
                      checked={Boolean(primary.aspectLocked)}
                      onChange={(event) =>
                        updateObject(
                          { ...primary, aspectLocked: event.target.checked },
                          true,
                        )
                      }
                      className="size-4 accent-[var(--accent)]"
                    />
                    {t('editor.aspectLocked')}
                  </label>
                )}
              </div>
              <div className="grid grid-cols-2 gap-2">
                <Button variant="outline" size="sm" onClick={duplicateSelected}>
                  <Copy className="size-3.5" />
                  {t('editor.duplicate')}
                </Button>
                <Button variant="danger" size="sm" onClick={deleteSelected}>
                  <Trash2 className="size-3.5" />
                  {t('editor.delete')}
                </Button>
              </div>
            </div>
          )}
          <div className="mt-4 border-t border-line pt-3 text-[10px] leading-relaxed text-muted">
            {t('editor.canvasHint')} {t('editor.dragHint')}
          </div>
        </aside>
      </div>

      <SignatureDialog
        open={signatureOpen}
        onClose={() => setSignatureOpen(false)}
        onUse={(dataUrl) => {
          addObject({
            id: uid(),
            type: 'image',
            x: 0.1,
            y: 0.1,
            w: 0.3,
            h: 0.1,
            dataUrl,
            opacity: 1,
          });
          setTool('select');
        }}
      />

      <Dialog
        open={signatureWarning}
        onClose={() => {
          setSignatureWarning(false);
            }}
        title={t('viewer.signatures')}
        description={t('viewer.signatureWarning')}
        footer={
          <>
            <Button
              variant="ghost"
              onClick={() => {
                setSignatureWarning(false);
                        }}
            >
              {t('common.cancel')}
            </Button>
            <Button
              variant="danger"
              loading={saving}
              onClick={() => {
                setSignatureWarning(false);
                void save(true);
              }}
            >
              {t('tools.confirmSignatures')}
            </Button>
          </>
        }
      >
        <p className="text-sm text-muted">{t('editor.existingTextNote')}</p>
      </Dialog>
    </div>
  );
}
