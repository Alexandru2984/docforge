import {
  useCallback,
  useEffect,
  useMemo,
  useRef,
  useState,
} from 'react';
import {
  BookOpen,
  ChevronLeft,
  ChevronRight,
  ChevronUp,
  ChevronDown,
  Download,
  Expand,
  FileSearch,
  List,
  Maximize2,
  Minimize2,
  PanelLeftClose,
  PanelLeftOpen,
  Printer,
  RotateCw,
  Search,
  ZoomIn,
  ZoomOut,
} from 'lucide-react';
import type { PDFDocumentProxy, PDFPageProxy } from 'pdfjs-dist';
import { TextLayer } from 'pdfjs-dist';
import { openPdf, pdfjsLib } from '@/lib/pdf';
import { useI18n } from '@/lib/i18n';
import { cn, safeStorageGet, safeStorageSet } from '@/lib/utils';
import { Badge, Button, Dialog, Input, Spinner, Tabs } from '@/components/ui';

type SidebarTab = 'thumbnails' | 'outline' | 'search' | null;

interface OutlineItem {
  title: string;
  page?: number;
  url?: string;
  children: OutlineItem[];
}

interface SearchHit {
  page: number;
  snippet: string;
  count: number;
}

const EXTERNAL_PROTOCOLS = new Set(['http:', 'https:', 'mailto:']);

function safeExternal(url: string): string | null {
  try {
    const parsed = new URL(url, window.location.href);
    if (!EXTERNAL_PROTOCOLS.has(parsed.protocol)) return null;
    return parsed.toString();
  } catch {
    return null;
  }
}

function highlightTextLayer(container: HTMLElement, query: string) {
  const needle = query.trim().toLowerCase();
  const spans = container.querySelectorAll<HTMLSpanElement>('span');
  spans.forEach((span) => {
    const text = span.textContent?.toLowerCase() ?? '';
    span.style.backgroundColor =
      needle && text.includes(needle) ? 'rgba(250, 204, 21, 0.5)' : '';
    span.style.borderRadius = '2px';
  });
}

function PdfPageView({
  pdf,
  pageNumber,
  scale,
  rotation,
  single,
  query,
  onVisible,
  onNavigate,
}: {
  pdf: PDFDocumentProxy;
  pageNumber: number;
  scale: number;
  rotation: number;
  single?: boolean;
  query: string;
  onVisible?: (page: number) => void;
  onNavigate?: (page: number) => void;
}) {
  const { t } = useI18n();
  const wrapperRef = useRef<HTMLDivElement>(null);
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const textRef = useRef<HTMLDivElement>(null);
  const [visible, setVisible] = useState(single);
  const [rendered, setRendered] = useState(false);
  const [size, setSize] = useState<{ width: number; height: number; ratio: number }>(
    { width: 0, height: 0, ratio: 1.414 },
  );
  const [annotations, setAnnotations] = useState<
    Array<{
      left: number;
      top: number;
      width: number;
      height: number;
      url?: string;
      page?: number;
    }>
  >([]);
  const pageRef = useRef<PDFPageProxy | null>(null);

  useEffect(() => {
    if (single) {
      setVisible(true);
      return;
    }
    const node = wrapperRef.current;
    if (!node) return;
    const observer = new IntersectionObserver(
      (entries) => {
        for (const entry of entries) {
          if (entry.isIntersecting) {
            setVisible(true);
            onVisible?.(pageNumber);
          }
        }
      },
      { rootMargin: '700px 0px', threshold: 0.01 },
    );
    observer.observe(node);
    return () => observer.disconnect();
  }, [pageNumber, single, onVisible]);

  useEffect(() => {
    if (!visible) return;
    let cancelled = false;
    let renderTask: { cancel: () => void } | null = null;
    let textLayer: TextLayer | null = null;

    (async () => {
      const page = await pdf.getPage(pageNumber);
      if (cancelled) return;
      pageRef.current = page;
      const viewport = page.getViewport({ scale, rotation });
      setSize({
        width: viewport.width,
        height: viewport.height,
        ratio: viewport.width / Math.max(1, viewport.height),
      });
      const canvas = canvasRef.current;
      const textDiv = textRef.current;
      if (!canvas || !textDiv) return;
      const ratio = Math.min(window.devicePixelRatio || 1, 2);
      canvas.width = Math.floor(viewport.width * ratio);
      canvas.height = Math.floor(viewport.height * ratio);
      canvas.style.width = `${viewport.width}px`;
      canvas.style.height = `${viewport.height}px`;
      const context = canvas.getContext('2d');
      if (!context) return;
      const task = page.render({
        canvas,
        canvasContext: context,
        viewport,
        transform: ratio === 1 ? undefined : [ratio, 0, 0, ratio, 0, 0],
      });
      renderTask = task;
      try {
        await task.promise;
      } catch (error) {
        if (!cancelled) {
          const name = (error as { name?: string })?.name;
          if (name !== 'RenderingCancelledException') console.warn(error);
        }
        return;
      }
      if (cancelled) return;
      setRendered(true);

      textDiv.replaceChildren();
      textDiv.style.setProperty('--scale-factor', String(viewport.scale));
      textDiv.style.width = `${viewport.width}px`;
      textDiv.style.height = `${viewport.height}px`;
      textLayer = new TextLayer({
        textContentSource: page.streamTextContent(),
        container: textDiv,
        viewport,
      });
      try {
        await textLayer.render();
        if (!cancelled) highlightTextLayer(textDiv, query);
      } catch {
        // Text layer failures should never block canvas viewing.
      }

      try {
        const raw = await page.getAnnotations({ intent: 'display' });
        if (cancelled) return;
        const next: typeof annotations = [];
        for (const annot of raw) {
          if (annot.subtype !== 'Link' || !annot.rect) continue;
          const rect = annot.rect as number[];
          const a = viewport.convertToViewportPoint(rect[0], rect[1]);
          const b = viewport.convertToViewportPoint(rect[2], rect[3]);
          const x1 = Math.min(a[0], b[0]);
          const x2 = Math.max(a[0], b[0]);
          const y1 = Math.min(a[1], b[1]);
          const y2 = Math.max(a[1], b[1]);
          let targetPage: number | undefined;
          if (annot.dest) {
            try {
              const destination = Array.isArray(annot.dest)
                ? annot.dest
                : await pdf.getDestination(annot.dest);
              if (destination && destination[0]) {
                const index = await pdf.getPageIndex(destination[0]);
                targetPage = index + 1;
              }
            } catch {
              targetPage = undefined;
            }
          }
          next.push({
            left: Math.min(x1, x2),
            top: Math.min(y1, y2),
            width: Math.abs(x2 - x1),
            height: Math.abs(y2 - y1),
            url: annot.url && safeExternal(annot.url) ? annot.url : undefined,
            page: targetPage,
          });
        }
        setAnnotations(next);
      } catch {
        setAnnotations([]);
      }
    })().catch((error) => {
      console.warn('PDF page render failed', error);
    });

    return () => {
      cancelled = true;
      renderTask?.cancel();
      textLayer?.cancel();
    };
  }, [pdf, pageNumber, scale, rotation, visible]);

  useEffect(() => {
    if (textRef.current) highlightTextLayer(textRef.current, query);
  }, [query, rendered]);

  const placeholderHeight = size.height || 780;

  return (
    <div
      ref={wrapperRef}
      id={`pdf-page-${pageNumber}`}
      className="pdf-page-shadow relative mx-auto bg-white"
      style={{
        width: size.width ? `${size.width}px` : '100%',
        minHeight: `${placeholderHeight}px`,
      }}
      role="group"
      aria-label={t('viewer.pageNumber', { page: pageNumber })}
      data-page={pageNumber}
    >
      <canvas ref={canvasRef} className="block" aria-hidden="true" />
      <div ref={textRef} className="textLayer" />
      {!rendered && (
        <div className="absolute inset-0 flex items-center justify-center bg-white/60">
          <Spinner />
        </div>
      )}
      {annotations.map((link, index) => {
        const style = {
          left: `${link.left}px`,
          top: `${link.top}px`,
          width: `${link.width}px`,
          height: `${link.height}px`,
        };
        if (link.url)
          return (
            <a
              key={index}
              href={link.url}
              target="_blank"
              rel="noopener noreferrer"
              className="absolute z-[3] rounded-sm ring-accent/60 hover:bg-accent/10 hover:ring-2"
              style={style}
              aria-label={link.url}
            />
          );
        if (link.page)
          return (
            <button
              key={index}
              type="button"
              onClick={(event) => {
                event.stopPropagation();
                onNavigate?.(link.page!);
              }}
              className="absolute z-[3] rounded-sm hover:bg-accent/10 hover:ring-2 hover:ring-accent/60"
              style={style}
              aria-label={`Go to page ${link.page}`}
            />
          );
        return null;
      })}
    </div>
  );
}

function PdfThumbnail({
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
      (entries) => {
        if (entries.some((entry) => entry.isIntersecting)) setVisible(true);
      },
      { rootMargin: '400px 0px' },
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
      const viewport = page.getViewport({ scale: 0.22 });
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
      if (canvas) {
        canvas.width = 0;
        canvas.height = 0;
      }
    };
  }, [pdf, pageNumber, visible]);

  return (
    <button
      ref={ref}
      type="button"
      onClick={onClick}
      className={cn(
        'group flex w-full flex-col items-center gap-1 rounded-lg border p-1.5 transition-colors',
        active
          ? 'border-accent bg-accent/5'
          : 'border-transparent hover:border-line hover:bg-surface-2/60',
      )}
      aria-current={active ? 'page' : undefined}
      aria-label={`Page ${pageNumber}`}
    >
      <canvas
        ref={canvasRef}
        className="w-full rounded border border-line/60 bg-white"
      />
      <span className={cn('text-[10px]', active ? 'text-accent' : 'text-muted')}>
        {pageNumber}
      </span>
    </button>
  );
}

function OutlineTree({
  items,
  onSelect,
}: {
  items: OutlineItem[];
  onSelect: (page: number) => void;
}) {
  return (
    <ul className="space-y-0.5">
      {items.map((item, index) => (
        <li key={`${item.title}-${index}`}>
          {item.page ? (
            <button
              type="button"
              onClick={() => onSelect(item.page!)}
              className="w-full rounded-md px-2 py-1.5 text-left text-xs leading-relaxed text-muted hover:bg-surface-2 hover:text-ink"
            >
              {item.title}
            </button>
          ) : item.url ? (
            <a
              href={item.url}
              target="_blank"
              rel="noopener noreferrer"
              className="block rounded-md px-2 py-1.5 text-xs leading-relaxed text-muted hover:bg-surface-2 hover:text-ink"
            >
              {item.title} ↗
            </a>
          ) : (
            <span className="block px-2 py-1.5 text-xs font-medium text-ink">
              {item.title}
            </span>
          )}
          {item.children.length > 0 && (
            <div className="ml-3 border-l border-line pl-2">
              <OutlineTree items={item.children} onSelect={onSelect} />
            </div>
          )}
        </li>
      ))}
    </ul>
  );
}

export interface PdfViewerProps {
  url: string;
  name: string;
  onDownload?: () => void;
  onEdit?: () => void;
  initialPage?: number;
}

export function PdfViewer({ url, name, onDownload, onEdit, initialPage }: PdfViewerProps) {
  const { t, language } = useI18n();
  const storageKey = useMemo(() => `docforge.viewer.${url.split('?')[0]}`, [url]);
  const savedPrefs = useMemo(() => {
    const raw = safeStorageGet('local', storageKey);
    if (!raw) return null;
    try {
      return JSON.parse(raw) as { page?: number; fit?: 'width' | 'page' | 'custom'; customScale?: number };
    } catch {
      return null;
    }
  }, [storageKey]);
  const [pdf, setPdf] = useState<PDFDocumentProxy | null>(null);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  const [passwordOpen, setPasswordOpen] = useState(false);
  const [password, setPassword] = useState('');
  const [passwordError, setPasswordError] = useState('');
  const passwordUpdate = useRef<((value: string) => void) | null>(null);
  const [currentPage, setCurrentPage] = useState(initialPage ?? savedPrefs?.page ?? 1);
  const [numPages, setNumPages] = useState(0);
  const [sidebar, setSidebar] = useState<SidebarTab>('thumbnails');
  const [viewRotation, setViewRotation] = useState(0);
  const [fit, setFit] = useState<'width' | 'page' | 'custom'>(savedPrefs?.fit ?? 'width');
  const [customScale, setCustomScale] = useState(savedPrefs?.customScale ?? 1.2);
  const [containerSize, setContainerSize] = useState({ width: 800, height: 900 });
  const [baseSize, setBaseSize] = useState({ width: 595, height: 842 });
  const [single, setSingle] = useState(false);
  const [spread, setSpread] = useState(false);
  const [fullscreen, setFullscreen] = useState(false);
  const [outline, setOutline] = useState<OutlineItem[]>([]);
  const [query, setQuery] = useState('');
  const [searchHits, setSearchHits] = useState<SearchHit[]>([]);
  const [activeHitIndex, setActiveHitIndex] = useState(0);
  const [searching, setSearching] = useState(false);
  const [searchDone, setSearchDone] = useState(false);
  const [retryToken, setRetryToken] = useState(0);
  const scrollRef = useRef<HTMLDivElement>(null);
  const viewerRef = useRef<HTMLDivElement>(null);
  const searchRunRef = useRef(0);
  const visibilityMapRef = useRef<Map<number, number>>(new Map());

  useEffect(() => {
    if (!numPages) return;
    safeStorageSet('local', storageKey, JSON.stringify({ page: currentPage, fit, customScale }));
  }, [storageKey, currentPage, fit, customScale, numPages]);

  useEffect(() => {
    let active = true;
    setLoading(true);
    setError('');
    setPdf(null);
    setSearchHits([]);
    setSearchDone(false);
    const task = openPdf(url, {
      onPassword: (update, reason) => {
        passwordUpdate.current = update;
        setPasswordOpen(true);
        if (reason === pdfjsLib.PasswordResponses.INCORRECT_PASSWORD) {
          setPasswordError(t('error.invalidPassword'));
        }
      },
    });
    task.promise
      .then(async (document) => {
        if (!active) return;
        setPdf(document);
        setPasswordOpen(false);
        setNumPages(document.numPages);
        const page = await document.getPage(1);
        const viewport = page.getViewport({ scale: 1, rotation: page.rotate + viewRotation });
        if (active) {
          setBaseSize({ width: viewport.width, height: viewport.height });
          setCurrentPage(() =>
            Math.min(Math.max(1, initialPage ?? 1), document.numPages),
          );
        }
        try {
          const raw = await document.getOutline();
          if (raw && active) {
            const mapItems = async (items: typeof raw): Promise<OutlineItem[]> =>
              Promise.all(
                items.map(async (item) => {
                  let pageNumber: number | undefined;
                  if (item.dest) {
                    try {
                      const destination = Array.isArray(item.dest)
                        ? item.dest
                        : await document.getDestination(item.dest);
                      if (destination?.[0]) {
                        pageNumber = (await document.getPageIndex(destination[0])) + 1;
                      }
                    } catch {
                      pageNumber = undefined;
                    }
                  }
                  return {
                    title: item.title,
                    page: pageNumber,
                    url: item.url ? safeExternal(item.url) ?? undefined : undefined,
                    children: item.items ? await mapItems(item.items) : [],
                  };
                }),
              );
            setOutline(await mapItems(raw));
          }
        } catch {
          setOutline([]);
        }
      })
      .catch((reason) => {
        if (!active) return;
        const name = (reason as { name?: string })?.name;
        if (name === 'PasswordException') {
          setPasswordOpen(true);
        } else {
          setError(t('viewer.error'));
        }
      })
      .finally(() => {
        if (active) setLoading(false);
      });
    return () => {
      active = false;
      task.destroy().catch(() => undefined);
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [url, retryToken]);

  useEffect(() => {
    const node = scrollRef.current;
    if (!node) return;
    const observer = new ResizeObserver((entries) => {
      const rect = entries[0]?.contentRect;
      if (rect) setContainerSize({ width: rect.width, height: rect.height });
    });
    observer.observe(node);
    return () => observer.disconnect();
  }, []);

  const scale = useMemo(() => {
    if (fit === 'custom') return customScale;
    const padding = 56;
    const widthScale = (containerSize.width - padding) / Math.max(1, baseSize.width);
    if (fit === 'width') return Math.max(0.15, widthScale);
    const heightScale = (containerSize.height - padding) / Math.max(1, baseSize.height);
    return Math.max(0.15, Math.min(widthScale, heightScale));
  }, [fit, customScale, containerSize, baseSize]);

  useEffect(() => {
    if (!pdf) return;
    pdf.getPage(1).then((page) => {
      const viewport = page.getViewport({
        scale: 1,
        rotation: page.rotate + viewRotation,
      });
      setBaseSize({ width: viewport.width, height: viewport.height });
    });
  }, [pdf, viewRotation]);

  const goToPage = useCallback(
    (page: number) => {
      const target = Math.min(Math.max(1, page), numPages || 1);
      setCurrentPage(target);
      if (window.innerWidth < 640) setSidebar(null);
      const element = document.getElementById(`pdf-page-${target}`);
      element?.scrollIntoView({ behavior: 'smooth', block: 'start' });
    },
    [numPages],
  );

  useEffect(() => {
    if (!single || !pdf) return;
    setCurrentPage((page) => Math.min(Math.max(1, page), numPages || 1));
  }, [single, pdf, numPages]);

  const onVisible = useCallback((page: number) => {
    visibilityMapRef.current.set(page, Date.now());
  }, []);

  useEffect(() => {
    if (single || !pdf) return;
    const root = scrollRef.current;
    if (!root) return;
    let raf = 0;
    const computeActive = () => {
      raf = 0;
      const rootRect = root.getBoundingClientRect();
      const center = rootRect.top + rootRect.height * 0.35;
      let bestPage = 1;
      let bestDistance = Number.POSITIVE_INFINITY;
      const nodes = root.querySelectorAll<HTMLElement>('[data-page]');
      nodes.forEach((node) => {
        const rect = node.getBoundingClientRect();
        const pageNo = Number(node.dataset.page);
        if (!pageNo) return;
        const dist = rect.top <= center && rect.bottom >= center
          ? 0
          : Math.min(Math.abs(rect.top - center), Math.abs(rect.bottom - center));
        if (dist < bestDistance) {
          bestDistance = dist;
          bestPage = pageNo;
        }
      });
      if (bestPage > 0) setCurrentPage(bestPage);
    };
    const onScroll = () => {
      if (!raf) raf = window.requestAnimationFrame(computeActive);
    };
    root.addEventListener('scroll', onScroll, { passive: true });
    return () => {
      root.removeEventListener('scroll', onScroll);
      if (raf) window.cancelAnimationFrame(raf);
    };
  }, [single, pdf, numPages]);

  const toggleFullscreen = async () => {
    if (!viewerRef.current) return;
    if (!document.fullscreenElement) {
      await viewerRef.current.requestFullscreen();
      setFullscreen(true);
    } else {
      await document.exitFullscreen();
      setFullscreen(false);
    }
  };

  useEffect(() => {
    const handler = () => setFullscreen(Boolean(document.fullscreenElement));
    document.addEventListener('fullscreenchange', handler);
    return () => document.removeEventListener('fullscreenchange', handler);
  }, []);

  useEffect(() => {
    const keyHandler = (event: KeyboardEvent) => {
      const target = event.target as HTMLElement;
      if (
        target.tagName === 'INPUT' ||
        target.tagName === 'TEXTAREA' ||
        target.tagName === 'SELECT' ||
        target.isContentEditable ||
        document.querySelector('dialog[open]')
      )
        return;
      if (event.key === 'ArrowDown' || event.key === 'PageDown') {
        event.preventDefault();
        goToPage(currentPage + 1);
      } else if (event.key === 'ArrowUp' || event.key === 'PageUp') {
        event.preventDefault();
        goToPage(currentPage - 1);
      } else if (event.key === '+') {
        setFit('custom');
        setCustomScale((value) => Math.min(5, value + 0.15));
      } else if (event.key === '-') {
        setFit('custom');
        setCustomScale((value) => Math.max(0.2, value - 0.15));
      }
    };
    window.addEventListener('keydown', keyHandler);
    return () => window.removeEventListener('keydown', keyHandler);
  }, [currentPage, goToPage]);

  const searchDocument = async () => {
    const needle = query.trim();
    const runId = ++searchRunRef.current;
    if (!pdf || !needle) {
      setSearchHits([]);
      setSearching(false);
      setSearchDone(false);
      return;
    }
    setSearching(true);
    setSearchDone(false);
    const hits: SearchHit[] = [];
    const maxPages = Math.min(pdf.numPages, 500);
    for (let pageNumber = 1; pageNumber <= maxPages; pageNumber += 1) {
      if (searchRunRef.current !== runId) return;
      try {
        const page = await pdf.getPage(pageNumber);
        const content = await page.getTextContent();
        const text = content.items
          .map((item) => ('str' in item ? item.str : ''))
          .join(' ');
        const normalized = text.toLowerCase();
        const target = needle.toLowerCase();
        let count = 0;
        let index = normalized.indexOf(target);
        let snippet = '';
        while (index >= 0) {
          count += 1;
          if (!snippet) snippet = text.slice(Math.max(0, index - 40), index + 90);
          index = normalized.indexOf(target, index + target.length);
          if (count > 50) break;
        }
        if (count > 0) hits.push({ page: pageNumber, count, snippet });
        if (hits.length >= 200) break;
      } catch {
        continue;
      }
      if (pageNumber % 25 === 0) {
        await new Promise((resolve) => setTimeout(resolve, 0));
      }
    }
    if (searchRunRef.current !== runId) return;
    setSearchHits(hits);
    setActiveHitIndex(0);
    setSearching(false);
    setSearchDone(true);
    if (hits.length > 0) goToPage(hits[0].page);
  };

  const jumpHit = (delta: number) => {
    if (searchHits.length === 0) return;
    const next = (activeHitIndex + delta + searchHits.length) % searchHits.length;
    setActiveHitIndex(next);
    goToPage(searchHits[next].page);
  };

  const printDocument = () => {
    const iframe = document.createElement('iframe');
    iframe.style.position = 'fixed';
    iframe.style.width = '0';
    iframe.style.height = '0';
    iframe.style.border = '0';
    iframe.src = url;
    iframe.onload = () => {
      try {
        iframe.contentWindow?.focus();
        iframe.contentWindow?.print();
      } catch {
        window.open(url, '_blank', 'noopener,noreferrer');
      } finally {
        window.setTimeout(() => iframe.remove(), 60_000);
      }
    };
    document.body.appendChild(iframe);
  };

  const outlineItems = outline;

  return (
    <div
      ref={viewerRef}
      className={cn(
        'flex flex-col overflow-hidden rounded-xl border border-line bg-surface-2/40',
        fullscreen ? 'fixed inset-0 z-50 rounded-none border-0' : 'h-[calc(100dvh-13rem)] min-h-[540px]',
      )}
    >
      <div className="flex flex-wrap items-center gap-1 border-b border-line bg-surface px-2 py-1.5">
        <Button
          variant="ghost"
          size="icon"
          onClick={() => setSidebar(sidebar ? null : 'thumbnails')}
          aria-label={sidebar ? t('viewer.closePanel') : t('viewer.thumbnails')}
        >
          {sidebar ? <PanelLeftClose className="size-4" /> : <PanelLeftOpen className="size-4" />}
        </Button>
        <div className="mx-1 h-5 w-px bg-line" />
        <Button
          variant="ghost"
          size="icon"
          disabled={currentPage <= 1}
          onClick={() => goToPage(currentPage - 1)}
          aria-label={t('viewer.previousPage')}
        >
          <ChevronLeft className="size-4" />
        </Button>
        <div className="flex items-center gap-1 text-xs">
          <Input
            value={currentPage}
            onChange={(event) => {
              const value = Number(event.target.value.replace(/\D/g, ''));
              if (value) setCurrentPage(Math.min(value, numPages || 1));
            }}
            onBlur={() => goToPage(currentPage)}
            onKeyDown={(event) => {
              if (event.key === 'Enter') goToPage(currentPage);
            }}
            className="h-8 w-12 text-center"
            aria-label={t('viewer.goToPage')}
          />
          <span className="text-muted">/ {numPages || '—'}</span>
        </div>
        <Button
          variant="ghost"
          size="icon"
          disabled={currentPage >= numPages}
          onClick={() => goToPage(currentPage + 1)}
          aria-label={t('viewer.nextPage')}
        >
          <ChevronRight className="size-4" />
        </Button>
        <div className="mx-1 h-5 w-px bg-line" />
        <Button
          variant="ghost"
          size="icon"
          onClick={() => {
            setFit('custom');
            setCustomScale((value) => Math.max(0.2, value - 0.15));
          }}
          aria-label={t('viewer.zoomOut')}
        >
          <ZoomOut className="size-4" />
        </Button>
        <span className="min-w-10 text-center text-[11px] text-muted">
          {Math.round(scale * 100)}%
        </span>
        <Button
          variant="ghost"
          size="icon"
          onClick={() => {
            setFit('custom');
            setCustomScale((value) => Math.min(5, value + 0.15));
          }}
          aria-label={t('viewer.zoomIn')}
        >
          <ZoomIn className="size-4" />
        </Button>
        <Button
          variant={fit === 'width' ? 'secondary' : 'ghost'}
          size="sm"
          onClick={() => setFit('width')}
          className="hidden sm:inline-flex"
        >
          {t('viewer.fitWidth')}
        </Button>
        <Button
          variant={fit === 'page' ? 'secondary' : 'ghost'}
          size="sm"
          onClick={() => setFit('page')}
          className="hidden sm:inline-flex"
        >
          {t('viewer.fitPage')}
        </Button>
        <Button
          variant="ghost"
          size="icon"
          onClick={() => setViewRotation((value) => (value + 90) % 360)}
          aria-label={t('viewer.rotate')}
        >
          <RotateCw className="size-4" />
        </Button>
        <Button
          variant={single ? 'secondary' : 'ghost'}
          size="icon"
          onClick={() => {
            setSingle((value) => !value);
            setSpread(false);
          }}
          aria-label={single ? t('viewer.continuous') : t('viewer.singlePage')}
          title={single ? t('viewer.continuous') : t('viewer.singlePage')}
        >
          {single ? <List className="size-4" /> : <Maximize2 className="size-4" />}
        </Button>
        <Button
          variant={spread ? 'secondary' : 'ghost'}
          size="icon"
          className="hidden md:inline-flex"
          onClick={() => {
            setSpread((value) => !value);
            setSingle(false);
          }}
          aria-label={language === 'ro' ? 'Două pagini' : 'Two-page spread'}
          title={language === 'ro' ? 'Două pagini' : 'Two-page spread'}
          aria-pressed={spread}
        >
          <BookOpen className="size-4" />
        </Button>
        <div className="ml-auto flex items-center gap-1">
          <Button
            variant="ghost"
            size="icon"
            onClick={printDocument}
            aria-label={language === 'ro' ? 'Tipărește' : 'Print'}
            title={language === 'ro' ? 'Tipărește' : 'Print'}
          >
            <Printer className="size-4" />
          </Button>
          <Button
            variant={sidebar === 'search' ? 'secondary' : 'ghost'}
            size="icon"
            onClick={() => setSidebar(sidebar === 'search' ? null : 'search')}
            aria-label={t('viewer.search')}
          >
            <Search className="size-4" />
          </Button>
          <Button
            variant="ghost"
            size="icon"
            onClick={() => void toggleFullscreen()}
            aria-label={fullscreen ? t('viewer.exitFullscreen') : t('viewer.fullscreen')}
          >
            {fullscreen ? <Minimize2 className="size-4" /> : <Expand className="size-4" />}
          </Button>
          {onDownload && (
            <Button variant="ghost" size="icon" onClick={onDownload} aria-label={t('viewer.download')}>
              <Download className="size-4" />
            </Button>
          )}
          {onEdit && (
            <Button variant="ghost" size="sm" onClick={onEdit} className="hidden sm:inline-flex">
              {t('common.edit')}
            </Button>
          )}
        </div>
      </div>

      <div className="relative flex min-h-0 flex-1">
        {sidebar && (
          <aside className="absolute inset-y-0 left-0 z-20 flex w-64 shrink-0 flex-col border-r border-line bg-surface shadow-xl sm:static sm:shadow-none">
            <div className="border-b border-line p-2">
              <Tabs
                value={sidebar === 'search' ? 'search' : sidebar}
                onChange={(value) => setSidebar(value as SidebarTab)}
                tabs={[
                  { value: 'thumbnails', label: t('viewer.thumbnails') },
                  { value: 'outline', label: t('viewer.outline') },
                  { value: 'search', label: t('viewer.search') },
                ]}
                className="text-xs"
              />
            </div>
            <div className="min-h-0 flex-1 overflow-y-auto p-2">
              {sidebar === 'thumbnails' && pdf && (
                <div className="space-y-2">
                  {Array.from({ length: numPages }, (_, index) => (
                    <PdfThumbnail
                      key={index + 1}
                      pdf={pdf}
                      pageNumber={index + 1}
                      active={currentPage === index + 1}
                      onClick={() => goToPage(index + 1)}
                    />
                  ))}
                </div>
              )}
              {sidebar === 'outline' && (
                <div>
                  {outlineItems.length === 0 ? (
                    <p className="px-2 py-4 text-xs text-muted">{t('common.none')}</p>
                  ) : (
                    <OutlineTree items={outlineItems} onSelect={goToPage} />
                  )}
                </div>
              )}
              {sidebar === 'search' && (
                <div className="space-y-3">
                  <form
                    onSubmit={(event) => {
                      event.preventDefault();
                      void searchDocument();
                    }}
                    className="space-y-2"
                  >
                    <Input
                      value={query}
                      onChange={(event) => setQuery(event.target.value)}
                      placeholder={t('viewer.searchPlaceholder')}
                      className="h-9 text-xs"
                      aria-label={t('viewer.searchPlaceholder')}
                    />
                    <Button type="submit" size="sm" className="w-full" loading={searching}>
                      {t('viewer.search')}
                    </Button>
                  </form>
                  {searching && (
                    <p className="text-xs text-muted">{t('common.loading')}</p>
                  )}
                  {searchDone && (
                    <div className="flex items-center justify-between gap-2 text-xs text-muted">
                      <span>
                        {t('viewer.searchResults', {
                          count: searchHits.reduce((total, hit) => total + hit.count, 0),
                        })}
                      </span>
                      {searchHits.length > 0 && (
                        <span className="flex items-center gap-0.5">
                          <span className="mr-1 font-mono text-[10px]">
                            {activeHitIndex + 1}/{searchHits.length}
                          </span>
                          <Button variant="ghost" size="icon" className="size-7" aria-label={t('viewer.previousPage')} onClick={() => jumpHit(-1)}>
                            <ChevronUp className="size-3.5" />
                          </Button>
                          <Button variant="ghost" size="icon" className="size-7" aria-label={t('viewer.nextPage')} onClick={() => jumpHit(1)}>
                            <ChevronDown className="size-3.5" />
                          </Button>
                        </span>
                      )}
                    </div>
                  )}
                  <div className="space-y-1">
                    {searchHits.map((hit, hitIdx) => (
                      <button
                        key={hit.page}
                        type="button"
                        onClick={() => {
                          setActiveHitIndex(hitIdx);
                          goToPage(hit.page);
                        }}
                        className={cn(
                          'w-full rounded-md border p-2 text-left hover:border-line hover:bg-surface-2',
                          hitIdx === activeHitIndex ? 'border-accent bg-accent/5' : 'border-transparent',
                        )}
                      >
                        <span className="text-[10px] font-medium text-accent">
                          {t('common.page')} {hit.page} · {hit.count}
                        </span>
                        <span className="mt-0.5 line-clamp-3 block text-[10px] leading-relaxed text-muted">
                          {hit.snippet}
                        </span>
                      </button>
                    ))}
                  </div>
                </div>
              )}
            </div>
          </aside>
        )}

        <div
          ref={scrollRef}
          className="min-h-0 flex-1 overflow-auto bg-surface-2/50 p-3 sm:p-6"
          tabIndex={0}
          aria-label={t('viewer.toolbar')}
        >
          {loading ? (
            <div className="flex h-full min-h-64 flex-col items-center justify-center gap-3 text-sm text-muted">
              <Spinner className="size-6" />
              {t('viewer.loading')}
            </div>
          ) : error ? (
            <div className="flex h-full min-h-64 flex-col items-center justify-center gap-3 text-center">
              <FileSearch className="size-8 text-muted" />
              <p className="text-sm text-muted">{error}</p>
              <Button variant="outline" size="sm" onClick={() => setRetryToken((v) => v + 1)}>
                {t('common.retry')}
              </Button>
            </div>
          ) : pdf ? (
            single ? (
              <div className="space-y-4">
                <PdfPageView
                  pdf={pdf}
                  pageNumber={currentPage}
                  scale={scale}
                  rotation={viewRotation}
                  single
                  query={query}
                  onNavigate={goToPage}
                />
              </div>
            ) : (
              <div className={cn(spread ? 'grid gap-4 md:grid-cols-2' : 'space-y-4')}>
                {Array.from({ length: numPages }, (_, index) => {
                  const pageNumber = index + 1;
                  const gap = 12;
                  const estimatedHeight = baseSize.height * scale * (spread ? 0.52 : 1) + gap;
                  return (
                    <div
                      key={pageNumber}
                      style={{
                        minHeight:
                          currentPage === pageNumber
                            ? undefined
                            : `${Math.max(80, estimatedHeight)}px`,
                      }}
                    >
                      <PdfPageView
                        pdf={pdf}
                        pageNumber={pageNumber}
                        scale={spread ? Math.max(0.15, scale * 0.48) : scale}
                        rotation={viewRotation}
                        query={query}
                        onVisible={onVisible}
                        onNavigate={goToPage}
                      />
                      <p className="mt-1 text-center text-[10px] text-muted">
                        {pageNumber} / {numPages}
                      </p>
                    </div>
                  );
                })}
              </div>
            )
          ) : null}
        </div>
      </div>

      <Dialog
        open={passwordOpen}
        onClose={() => {
          setPasswordOpen(false);
          setPasswordError('');
        }}
        title={t('viewer.passwordTitle')}
        description={t('viewer.passwordBody')}
        size="sm"
        footer={
          <>
            <Button
              variant="ghost"
              onClick={() => {
                setPasswordOpen(false);
                setPasswordError('');
              }}
            >
              {t('common.cancel')}
            </Button>
            <Button
              onClick={() => {
                if (!passwordUpdate.current || !password) return;
                passwordUpdate.current(password);
                setPassword('');
                setPasswordError('');
              }}
            >
              {t('viewer.passwordSubmit')}
            </Button>
          </>
        }
      >
        <Input
          type="password"
          value={password}
          onChange={(event) => setPassword(event.target.value)}
          autoFocus
          onKeyDown={(event) => {
            if (event.key === 'Enter' && passwordUpdate.current) {
              passwordUpdate.current(password);
              setPassword('');
            }
          }}
          aria-label={t('tool.password')}
        />
        {passwordError && <p className="mt-2 text-xs text-danger">{passwordError}</p>}
        <p className="mt-2 text-[11px] text-muted">
          {t('tool.passwordHint')}
        </p>
      </Dialog>

      <div className="flex items-center justify-between border-t border-line bg-surface px-3 py-1.5 text-[10px] text-muted">
        <span className="truncate">{name}</span>
        <span className="flex items-center gap-2">
          <Badge>{t('viewer.pageOf', { page: currentPage, total: numPages || '—' })}</Badge>
          <span className="hidden sm:inline">{t('viewer.selectTextHint')}</span>
        </span>
      </div>
    </div>
  );
}
