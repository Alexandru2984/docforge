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
  ArrowLeft,
  Circle,
  Copy,
  FileText,
  Highlighter,
  ImagePlus,
  Minus,
  Move,
  PenLine,
  Redo2,
  Save,
  Square,
  Trash2,
  Type,
  Undo2,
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
import { cn, clamp } from '@/lib/utils';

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
  dataUrl?: string;
  points?: Array<[number, number]>;
  x2?: number;
  y2?: number;
}

type PageObjects = Record<number, EditorObject[]>;

interface DragState {
  mode: 'move' | 'resize' | 'draw' | 'ink';
  pointerId: number;
  start: { x: number; y: number };
  initial?: EditorObject;
  snapshot: PageObjects;
  objectId?: string;
}

const EMPTY_PAGE: EditorObject[] = [];
const IMAGE_LIMIT = 6 * 1024 * 1024;

function uid() {
  return crypto.randomUUID();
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
    (async () => {
      const page = await pdf.getPage(pageNumber);
      if (cancelled || !canvasRef.current) return;
      const viewport = page.getViewport({ scale: 0.18 });
      const ratio = Math.min(window.devicePixelRatio || 1, 2);
      const canvas = canvasRef.current;
      canvas.width = Math.floor(viewport.width * ratio);
      canvas.height = Math.floor(viewport.height * ratio);
      const context = canvas.getContext('2d');
      if (!context) return;
      await page
        .render({
          canvas,
          canvasContext: context,
          viewport,
          transform: ratio === 1 ? undefined : [ratio, 0, 0, ratio, 0, 0],
        })
        .promise.catch(() => undefined);
    })();
    return () => {
      cancelled = true;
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
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const drawing = useRef(false);
  const last = useRef<{ x: number; y: number } | null>(null);

  useEffect(() => {
    if (!open) return;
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
              if (dataUrl) onUse(dataUrl);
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
  const [selectedId, setSelectedId] = useState<string | null>(null);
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
  const savedJson = useRef('{}');
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const pageRef = useRef<HTMLDivElement>(null);
  const scrollRef = useRef<HTMLDivElement>(null);
  const drag = useRef<DragState | null>(null);
  const loadTask = useRef<ReturnType<typeof openPdf> | null>(null);
  usePageMeta({ title: 'Editor — DocForge', noindex: true });

  const selected = useMemo(
    () => (selectedId ? (pages[pageNumber] ?? []).find((item) => item.id === selectedId) ?? null : null),
    [pages, pageNumber, selectedId],
  );
  const pageObjects = pages[pageNumber] ?? EMPTY_PAGE;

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
    savedJson.current = JSON.stringify({ pages: {} });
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
        savedJson.current = JSON.stringify({ pages: payloadPages });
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

  const currentJson = useMemo(() => JSON.stringify({ pages }), [pages]);

  useEffect(() => {
    if (draftReady && currentJson !== savedJson.current) setDirty(true);
  }, [currentJson, draftReady]);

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
        savedJson.current = currentJson;
        setDirty(false);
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
      currentJson,
      t,
      toast,
    ],
  );

  useEffect(() => {
    if (!draftReady || !dirty || draftConflict) return;
    const timer = window.setTimeout(() => void persistDraft(false), 1500);
    return () => window.clearTimeout(timer);
  }, [currentJson, dirty, draftReady, draftConflict, persistDraft]);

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
      savedJson.current = JSON.stringify({ pages: payloadPages });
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
      savedJson.current = currentJson;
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
      else setPages(next);
    },
    [pages, pageObjects, pageNumber, commit],
  );

  const addObject = useCallback(
    (object: EditorObject) => {
      commit({ ...pages, [pageNumber]: [...pageObjects, object] });
      setSelectedId(object.id);
    },
    [pages, pageObjects, pageNumber, commit],
  );

  const deleteSelected = useCallback(() => {
    if (!selectedId) return;
    commit({
      ...pages,
      [pageNumber]: pageObjects.filter((item) => item.id !== selectedId),
    });
    setSelectedId(null);
  }, [pages, pageNumber, pageObjects, selectedId, commit]);

  const duplicateSelected = useCallback(() => {
    if (!selected) return;
    const copy: EditorObject = {
      ...structuredClone(selected),
      id: uid(),
      x: clamp(selected.x + 0.025, 0, Math.max(0, 1 - selected.w)),
      y: clamp(selected.y + 0.025, 0, Math.max(0, 1 - selected.h)),
    };
    addObject(copy);
  }, [selected, addObject]);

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
      if (target.tagName === 'INPUT' || target.tagName === 'TEXTAREA' || target.isContentEditable)
        return;
      if ((event.ctrlKey || event.metaKey) && event.key.toLowerCase() === 'z') {
        event.preventDefault();
        if (event.shiftKey) redo();
        else undo();
      } else if (
        (event.ctrlKey || event.metaKey) &&
        event.key.toLowerCase() === 'd'
      ) {
        event.preventDefault();
        duplicateSelected();
      } else if (event.key === 'Delete' || event.key === 'Backspace') {
        if (selectedId) {
          event.preventDefault();
          deleteSelected();
        }
      } else if (
        selected &&
        ['ArrowLeft', 'ArrowRight', 'ArrowUp', 'ArrowDown'].includes(event.key)
      ) {
        event.preventDefault();
        const amount = event.shiftKey ? 0.02 : 0.005;
        const dx = event.key === 'ArrowLeft' ? -amount : event.key === 'ArrowRight' ? amount : 0;
        const dy = event.key === 'ArrowUp' ? -amount : event.key === 'ArrowDown' ? amount : 0;
        updateObject(
          {
            ...selected,
            x: clamp(selected.x + dx, 0, Math.max(0, 1 - selected.w)),
            y: clamp(selected.y + dy, 0, Math.max(0, 1 - selected.h)),
          },
          true,
        );
      } else if (event.key === 'Escape') {
        setSelectedId(null);
        setTool('select');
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
    setSelectedId(null);
    if (tool === 'select') return;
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
    setSelectedId(object.id);
    if (tool !== 'select') return;
    const point = pointerPosition(event);
    drag.current = {
      mode: 'move',
      pointerId: event.pointerId,
      start: point,
      initial: object,
      objectId: object.id,
      snapshot: clonePages(pages),
    };
    event.currentTarget.setPointerCapture(event.pointerId);
  };

  const onPointerMove = (event: ReactPointerEvent<HTMLDivElement>) => {
    const state = drag.current;
    if (!state || !state.initial) return;
    const point = pointerPosition(event);
    const object = state.initial;
    if (state.mode === 'move') {
      const dx = point.x - state.start.x;
      const dy = point.y - state.start.y;
      if (object.type === 'line') {
        const x2 = object.x2 ?? object.x + object.w;
        const y2 = object.y2 ?? object.y + object.h;
        updateObject(
          {
            ...object,
            x: clamp(object.x + dx, 0, 1),
            y: clamp(object.y + dy, 0, 1),
            x2: clamp(x2 + dx, 0, 1),
            y2: clamp(y2 + dy, 0, 1),
          },
          false,
        );
      } else if (object.type === 'ink' && object.points) {
        updateObject(
          {
            ...object,
            points: object.points.map(([x, y]) => [clamp(x + dx, 0, 1), clamp(y + dy, 0, 1)]),
          },
          false,
        );
      } else {
        updateObject(
          {
            ...object,
            x: clamp(object.x + dx, 0, 1 - object.w),
            y: clamp(object.y + dy, 0, 1 - object.h),
          },
          false,
        );
      }
    } else if (state.mode === 'resize') {
      const dx = point.x - state.start.x;
      const dy = point.y - state.start.y;
      updateObject(
        {
          ...object,
          w: clamp(object.w + dx, 0.02, 1 - object.x),
          h: clamp(object.h + dy, 0.02, 1 - object.y),
        },
        false,
      );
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
    } else if (state.mode === 'ink' && object.points) {
      const nextPoints = [...object.points, [point.x, point.y] as [number, number]];
      if (nextPoints.length % 2 === 0)
        updateObject({ ...object, points: nextPoints }, false);
    }
  };

  const onPointerUp = () => {
    const state = drag.current;
    if (!state) return;
    drag.current = null;
    if (state.snapshot) {
      setHistory((current) => [...current.slice(-49), state.snapshot]);
      setFuture([]);
    }
    if (state.mode === 'draw' || state.mode === 'ink') setTool('select');
  };

  const addImageObject = async (file: File) => {
    if (file.size > IMAGE_LIMIT) {
      toast.error(t('editor.imageTooLarge'));
      return;
    }
    const dataUrl = await fileToDataUrl(file);
    const image = new Image();
    image.onload = () => {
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
        if (objects.length > 0) overlay[page] = objects;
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
          params: {
            overlay: { pages: overlay },
            name: doc.name.replace(/\.pdf$/i, '') + '-edited.pdf',
            confirm_signatures: confirmSignatures,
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

  return (
    <div className="space-y-3">
      <div className="flex flex-wrap items-center justify-between gap-2">
        <div className="flex min-w-0 items-center gap-2">
          <Link
            to={`/app/documents/${doc.id}`}
            className="inline-flex items-center gap-1.5 text-xs text-muted hover:text-ink"
          >
            <ArrowLeft className="size-3.5" />
            {t('common.back')}
          </Link>
          <h1 className="truncate font-serif text-lg font-semibold">{doc.name}</h1>
          <span className="text-xs text-muted">{t('editor.title')}</span>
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
          <span className="hidden px-2 text-[10px] text-muted md:inline">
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
            <span className="px-2 text-[11px] text-muted">
              {t('editor.page')} {pageNumber} / {numPages}
            </span>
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
              {pageObjects.map((object) => {
                const box = boundingBox(object);
                const isSelected = object.id === selectedId;
                if (object.type === 'line' || object.type === 'ink') {
                  const points =
                    object.type === 'ink'
                      ? (object.points ?? []).map(([x, y]) => `${x * 1000},${y * 1000}`).join(' ')
                      : `${object.x * 1000},${object.y * 1000} ${(object.x2 ?? 0) * 1000},${(object.y2 ?? 0) * 1000}`;
                  return (
                    <div
                      key={object.id}
                      className={cn('absolute z-[2] cursor-move', isSelected && 'ring-1 ring-accent')}
                      style={{
                        left: `${box.x * 100}%`,
                        top: `${box.y * 100}%`,
                        width: `${Math.max(0.01, box.w) * 100}%`,
                        height: `${Math.max(0.01, box.h) * 100}%`,
                      }}
                      onPointerDown={(event) => onObjectPointerDown(event, object)}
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
                      backgroundColor:
                        object.type === 'highlight'
                          ? object.color ?? '#fde68a'
                          : object.fill && (object.type === 'rect' || object.type === 'ellipse')
                            ? object.color ?? '#0f766e'
                            : undefined,
                      border:
                        object.type === 'rect' && object.stroke
                          ? `${Math.max(1, (object.strokeWidth ?? 2) * scale)}px solid ${object.strokeColor ?? object.color}`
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
                      lineHeight: 1.25,
                      textAlign: object.align ?? 'left',
                    }}
                    onPointerDown={(event) => onObjectPointerDown(event, object)}
                  >
                    {object.type === 'text' && object.text}
                    {object.type === 'image' && object.dataUrl && (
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
          {!selected ? (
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
                      <li key={object.id}>
                        <button
                          type="button"
                          onClick={() => setSelectedId(object.id)}
                          className="flex w-full items-center gap-2 rounded-md px-2 py-1.5 text-left text-xs hover:bg-surface-2"
                        >
                          <span className="size-2 rounded-full bg-accent/60" />
                          {object.type === 'text'
                            ? object.text?.slice(0, 24) || t('editor.text')
                            : t(`editor.${object.type === 'highlight' ? 'highlight' : object.type}`)}
                        </button>
                      </li>
                    ))}
                  </ul>
                )}
              </div>
            </>
          ) : (
            <div className="mt-3 space-y-3">
              <p className="text-xs text-muted">
                {t(`editor.${selected.type === 'highlight' ? 'highlight' : selected.type}`)}
              </p>
              {selected.type === 'text' && (
                <>
                  <Field label={t('editor.textContent')}>
                    <Textarea
                      value={selected.text ?? ''}
                      onChange={(event) =>
                        updateObject({ ...selected, text: event.target.value }, true)
                      }
                      rows={4}
                    />
                  </Field>
                  <div className="grid grid-cols-2 gap-2">
                    <Field label={t('editor.fontSize')}>
                      <Input
                        type="number"
                        min={6}
                        max={200}
                        value={selected.fontSize ?? 14}
                        onChange={(event) =>
                          updateObject(
                            { ...selected, fontSize: Number(event.target.value) || 14 },
                            true,
                          )
                        }
                      />
                    </Field>
                    <Field label={t('editor.fontFamily')}>
                      <Select
                        value={selected.fontFamily ?? 'sans'}
                        onChange={(event) =>
                          updateObject({ ...selected, fontFamily: event.target.value }, true)
                        }
                      >
                        <option value="sans">{t('editor.sans')}</option>
                        <option value="serif">{t('editor.serif')}</option>
                        <option value="mono">{t('editor.mono')}</option>
                      </Select>
                    </Field>
                  </div>
                  <div className="grid grid-cols-2 gap-2">
                    <Field label={t('editor.color')}>
                      <Input
                        type="color"
                        value={selected.color ?? '#111111'}
                        onChange={(event) =>
                          updateObject({ ...selected, color: event.target.value }, true)
                        }
                        className="p-1"
                      />
                    </Field>
                    <Field label={t('editor.align')}>
                      <Select
                        value={selected.align ?? 'left'}
                        onChange={(event) =>
                          updateObject(
                            { ...selected, align: event.target.value as 'left' | 'center' | 'right' },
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
                </>
              )}
              {(selected.type === 'rect' ||
                selected.type === 'ellipse' ||
                selected.type === 'highlight' ||
                selected.type === 'line' ||
                selected.type === 'ink') && (
                <>
                  <Field label={t('editor.color')}>
                    <Input
                      type="color"
                      value={selected.color ?? '#0f766e'}
                      onChange={(event) =>
                        updateObject({ ...selected, color: event.target.value }, true)
                      }
                      className="p-1"
                    />
                  </Field>
                  <Field label={t('editor.strokeWidth')}>
                    <Input
                      type="number"
                      min={1}
                      max={40}
                      value={selected.strokeWidth ?? 2}
                      onChange={(event) =>
                        updateObject(
                          { ...selected, strokeWidth: Number(event.target.value) || 2 },
                          true,
                        )
                      }
                    />
                  </Field>
                  {(selected.type === 'rect' || selected.type === 'ellipse') && (
                    <label className="flex items-center gap-2 text-xs">
                      <input
                        type="checkbox"
                        checked={Boolean(selected.fill)}
                        onChange={(event) =>
                          updateObject({ ...selected, fill: event.target.checked }, true)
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
                  value={selected.opacity ?? 1}
                  onChange={(event) =>
                    updateObject(
                      { ...selected, opacity: Number(event.target.value) },
                      false,
                    )
                  }
                  onPointerUp={() => updateObject(selected, true)}
                />
              </Field>
              <div className="grid grid-cols-2 gap-2">
                <Field label="W">
                  <Input
                    type="number"
                    step={0.01}
                    min={0}
                    max={1}
                    value={Number(selected.w.toFixed(2))}
                    onChange={(event) =>
                      updateObject(
                        { ...selected, w: clamp(Number(event.target.value), 0.02, 1) },
                        true,
                      )
                    }
                    disabled={selected.type === 'line' || selected.type === 'ink'}
                  />
                </Field>
                <Field label="H">
                  <Input
                    type="number"
                    step={0.01}
                    min={0}
                    max={1}
                    value={Number(selected.h.toFixed(2))}
                    onChange={(event) =>
                      updateObject(
                        { ...selected, h: clamp(Number(event.target.value), 0.02, 1) },
                        true,
                      )
                    }
                    disabled={selected.type === 'line' || selected.type === 'ink'}
                  />
                </Field>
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
