import { useEffect, useRef, useState, type RefObject } from 'react';
import { Link, useParams, useSearchParams } from 'react-router-dom';
import { ArrowLeft, ArrowRight, Columns2, Contrast, Layers, RefreshCw, SlidersHorizontal } from 'lucide-react';
import type { PDFDocumentProxy } from 'pdfjs-dist';
import { api } from '@/lib/api';
import { useI18n, errorMessage } from '@/lib/i18n';
import { usePageMeta } from '@/lib/hooks';
import { openPdf } from '@/lib/pdf';
import type { Doc, Job } from '@/lib/types';
import { Alert, Badge, Button, ButtonLink, Card, Spinner } from '@/components/ui';
import { cn, formatBytes } from '@/lib/utils';

function ComparePageCanvas({
  pdf,
  pageNumber,
  width,
}: {
  pdf: PDFDocumentProxy;
  pageNumber: number;
  width: number;
}) {
  const ref = useRef<HTMLDivElement>(null);
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const [visible, setVisible] = useState(false);
  const [height, setHeight] = useState(0);

  useEffect(() => {
    const node = ref.current;
    if (!node) return;
    const observer = new IntersectionObserver(
      (entries) => setVisible(entries.some((entry) => entry.isIntersecting)),
      { rootMargin: '600px' },
    );
    observer.observe(node);
    return () => observer.disconnect();
  }, []);

  useEffect(() => {
    if (!visible || width <= 0) return;
    let cancelled = false;
    let renderTask: { cancel: () => void } | null = null;
    const canvas = canvasRef.current;
    (async () => {
      const page = await pdf.getPage(pageNumber);
      if (cancelled || !canvas) return;
      const base = page.getViewport({ scale: 1 });
      const scale = width / Math.max(1, base.width);
      const viewport = page.getViewport({ scale });
      setHeight(viewport.height);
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
  }, [visible, width, pdf, pageNumber]);

  return (
    <div ref={ref} className="bg-white" style={{ minHeight: height || 700 }}>
      <canvas ref={canvasRef} className="block" />
    </div>
  );
}

function ComparePane({
  doc,
  scrollRef,
  onScroll,
  width,
  pageIdPrefix,
}: {
  doc: Doc;
  scrollRef: RefObject<HTMLDivElement | null>;
  onScroll: (ratio: number) => void;
  width: number;
  pageIdPrefix: string;
}) {
  const { t } = useI18n();
  const [pdf, setPdf] = useState<PDFDocumentProxy | null>(null);
  const [error, setError] = useState('');

  useEffect(() => {
    let active = true;
    const task = openPdf(doc.download_url);
    task.promise
      .then((document) => active && setPdf(document))
      .catch((reason) => active && setError(errorMessage(t, reason)));
    return () => {
      active = false;
      void task.destroy();
    };
  }, [doc.download_url, t]);

  return (
    <div className="flex min-w-0 flex-col rounded-xl border border-line bg-surface">
      <div className="flex items-center justify-between gap-2 border-b border-line px-3 py-2">
        <Link to={`/app/documents/${doc.id}`} className="min-w-0 truncate text-sm font-medium hover:text-accent">
          {doc.name}
        </Link>
        <div className="flex shrink-0 items-center gap-1.5 text-[10px] text-muted">
          <Badge>{doc.page_count}p</Badge>
          <Badge>{formatBytes(doc.size_bytes)}</Badge>
        </div>
      </div>
      <div
        ref={scrollRef}
        role="region"
        aria-label={doc.name}
        tabIndex={0}
        onScroll={(event) => {
          const node = event.currentTarget;
          const max = node.scrollHeight - node.clientHeight;
          if (max > 0) onScroll(node.scrollTop / max);
        }}
        className="h-[calc(100dvh-18rem)] overflow-auto bg-surface-2/60 p-3"
      >
        {error ? (
          <Alert tone="danger">{error}</Alert>
        ) : !pdf ? (
          <div className="flex h-full items-center justify-center">
            <Spinner />
          </div>
        ) : (
          <div className="space-y-3">
            {Array.from({ length: pdf.numPages }, (_, index) => (
              <div key={index + 1} id={`${pageIdPrefix}-page-${index + 1}`}>
                <ComparePageCanvas
                  pdf={pdf}
                  pageNumber={index + 1}
                  width={Math.max(200, width - 28)}
                />
              </div>
            ))}
          </div>
        )}
      </div>
    </div>
  );
}

function OverlayCompare({
  left,
  right,
  page,
  width,
  opacity,
  mode,
  split,
  onSplitChange,
}: {
  left: Doc;
  right: Doc;
  page: number;
  width: number;
  opacity: number;
  mode: 'overlay' | 'slider' | 'diff';
  split: number;
  onSplitChange: (value: number) => void;
}) {
  const { t, language } = useI18n();
  const [leftPdf, setLeftPdf] = useState<PDFDocumentProxy | null>(null);
  const [rightPdf, setRightPdf] = useState<PDFDocumentProxy | null>(null);
  const [overlayError, setOverlayError] = useState('');
  const frameRef = useRef<HTMLDivElement>(null);
  const draggingRef = useRef(false);
  useEffect(() => {
    let active = true;
    setOverlayError('');
    setLeftPdf(null);
    setRightPdf(null);
    const leftTask = openPdf(left.download_url);
    const rightTask = openPdf(right.download_url);
    leftTask.promise
      .then((document) => active && setLeftPdf(document))
      .catch((reason) => active && setOverlayError(errorMessage(t, reason)));
    rightTask.promise
      .then((document) => active && setRightPdf(document))
      .catch((reason) => active && setOverlayError(errorMessage(t, reason)));
    return () => {
      active = false;
      void leftTask.destroy();
      void rightTask.destroy();
    };
  }, [left.download_url, right.download_url, t]);
  if (overlayError) return <Alert tone="danger">{overlayError}</Alert>;
  if (!leftPdf || !rightPdf) {
    return (
      <div className="flex h-96 items-center justify-center rounded-xl border border-line bg-surface">
        <Spinner />
      </div>
    );
  }
  const pageCount = Math.min(leftPdf.numPages, rightPdf.numPages);
  if (page > pageCount) {
    return (
      <Alert tone="info">
        {language === 'ro'
          ? `Suprapunerea este disponibilă pentru paginile prezente în ambele documente (1–${pageCount}).`
          : `Overlay is available for pages present in both documents (1–${pageCount}).`}
      </Alert>
    );
  }
  const renderWidth = Math.max(240, Math.min(960, width - 40));
  const moveSplit = (clientX: number) => {
    const rect = frameRef.current?.getBoundingClientRect();
    if (!rect || rect.width <= 0) return;
    onSplitChange(Math.round(Math.min(100, Math.max(0, ((clientX - rect.left) / rect.width) * 100))));
  };
  return (
    <div className="rounded-xl border border-line bg-surface p-3">
      <div
        ref={frameRef}
        className={cn(
          'relative mx-auto max-w-full overflow-hidden rounded border border-line bg-white shadow-sm',
          mode === 'slider' && 'cursor-ew-resize touch-none select-none',
        )}
        style={{ width: renderWidth }}
        onPointerDown={(event) => {
          if (mode !== 'slider') return;
          draggingRef.current = true;
          event.currentTarget.setPointerCapture(event.pointerId);
          moveSplit(event.clientX);
        }}
        onPointerMove={(event) => {
          if (mode === 'slider' && draggingRef.current) moveSplit(event.clientX);
        }}
        onPointerUp={() => {
          draggingRef.current = false;
        }}
      >
        <ComparePageCanvas pdf={leftPdf} pageNumber={page} width={renderWidth} />
        {mode === 'slider' ? (
          <>
            <div
              className="pointer-events-none absolute inset-0"
              style={{ clipPath: `inset(0 0 0 ${split}%)` }}
            >
              <ComparePageCanvas pdf={rightPdf} pageNumber={page} width={renderWidth} />
            </div>
            <div
              className="pointer-events-none absolute inset-y-0 z-10 w-0.5 bg-accent shadow"
              style={{ left: `${split}%` }}
            >
              <span className="absolute left-1/2 top-1/2 flex size-8 -translate-x-1/2 -translate-y-1/2 items-center justify-center rounded-full border-2 border-white bg-accent text-[10px] font-bold text-white shadow-lg">
                ↔
              </span>
            </div>
            <span className="pointer-events-none absolute left-2 top-2 rounded bg-black/60 px-2 py-0.5 text-[10px] font-medium text-white">
              A: {left.name}
            </span>
            <span className="pointer-events-none absolute right-2 top-2 rounded bg-black/60 px-2 py-0.5 text-[10px] font-medium text-white">
              B: {right.name}
            </span>
          </>
        ) : (
          <div
            className="pointer-events-none absolute inset-0"
            style={{
              opacity: mode === 'diff' ? 1 : opacity,
              mixBlendMode: mode === 'diff' ? 'difference' : 'normal',
            }}
          >
            <ComparePageCanvas pdf={rightPdf} pageNumber={page} width={renderWidth} />
          </div>
        )}
      </div>
      {mode === 'diff' && (
        <p className="mt-2 text-center text-xs text-muted">
          {language === 'ro'
            ? 'Zonele identice apar negre; diferențele vizuale ies în evidență colorat.'
            : 'Identical pixels appear black; visual differences stand out in bright color.'}
        </p>
      )}
    </div>
  );
}

export function ComparePage() {
  const { left = '', right = '' } = useParams();
  const { t } = useI18n();
  const [docs, setDocs] = useState<[Doc, Doc] | null>(null);
  const [error, setError] = useState('');
  const [sync, setSync] = useState(true);
  const [width, setWidth] = useState(500);
  const [mode, setMode] = useState<'side' | 'overlay' | 'slider' | 'diff'>('side');
  const [opacity, setOpacity] = useState(50);
  const [split, setSplit] = useState(50);
  const [page, setPage] = useState(1);
  const [params] = useSearchParams();
  const [job, setJob] = useState<Job | null>(null);
  const leftRef = useRef<HTMLDivElement>(null);
  const rightRef = useRef<HTMLDivElement>(null);
  const syncing = useRef(false);
  const gridRef = useRef<HTMLDivElement>(null);
  usePageMeta({ title: `${t('page.compare')} — DocForge`, noindex: true });

  useEffect(() => {
    Promise.all([api<Doc>(`/documents/${left}`), api<Doc>(`/documents/${right}`)])
      .then(([a, b]) => setDocs([a, b]))
      .catch((reason) => setError(errorMessage(t, reason)));
    const jobId = params.get('job');
    if (jobId) {
      api<{ job: Job }>(`/jobs/${jobId}`)
        .then((response) => setJob(response.job))
        .catch(() => undefined);
    } else {
      setJob(null);
    }
  }, [left, right, t, params]);

  useEffect(() => {
    const node = gridRef.current;
    if (!node) return;
    const updateWidth = (rectWidth: number) => {
      const twoCols = window.matchMedia('(min-width: 1024px)').matches;
      setWidth(twoCols ? Math.max(240, rectWidth / 2 - 6) : Math.max(240, rectWidth));
    };
    updateWidth(node.getBoundingClientRect().width);
    const observer = new ResizeObserver((entries) => {
      const rect = entries[0]?.contentRect;
      if (rect) updateWidth(rect.width);
    });
    observer.observe(node);
    return () => observer.disconnect();
  }, [mode, docs]);

  const syncScroll = (target: 'left' | 'right', ratio: number) => {
    if (!sync || syncing.current) return;
    syncing.current = true;
    const other = target === 'left' ? rightRef.current : leftRef.current;
    if (other) {
      const max = other.scrollHeight - other.clientHeight;
      other.scrollTop = ratio * max;
    }
    window.setTimeout(() => {
      syncing.current = false;
    }, 30);
  };

  if (error) return <Alert tone="danger">{error}</Alert>;
  if (!docs)
    return (
      <div className="flex justify-center py-20">
        <Spinner />
      </div>
    );

  return (
    <div className="space-y-3">
      <div className="flex flex-wrap items-center justify-between gap-2">
        <div>
          <Link to="/app/jobs" className="inline-flex items-center gap-1.5 text-xs text-muted hover:text-ink">
            <ArrowLeft className="size-3.5" /> {t('nav.jobs')}
          </Link>
          <h1 className="mt-1 font-serif text-2xl font-semibold tracking-tight">
            {t('tool.compare')}
          </h1>
        </div>
        <div className="flex flex-wrap items-center gap-2">
          <Button variant={mode === 'side' ? 'secondary' : 'outline'} size="sm" onClick={() => setMode('side')}>
            <Columns2 className="size-3.5" /> {t('compare.sideBySide')}
          </Button>
          <Button variant={mode === 'slider' ? 'secondary' : 'outline'} size="sm" onClick={() => setMode('slider')}>
            <SlidersHorizontal className="size-3.5" /> {t('compare.slider')}
          </Button>
          <Button variant={mode === 'overlay' ? 'secondary' : 'outline'} size="sm" onClick={() => setMode('overlay')}>
            <Layers className="size-3.5" /> {t('compare.overlay')}
          </Button>
          <Button variant={mode === 'diff' ? 'secondary' : 'outline'} size="sm" onClick={() => setMode('diff')}>
            <Contrast className="size-3.5" /> {t('compare.diff')}
          </Button>
          <Button variant={sync ? 'secondary' : 'outline'} size="sm" onClick={() => setSync(!sync)} aria-pressed={sync}>
            {t('compare.syncScroll')}
          </Button>
          <ButtonLink to={`/app/tools/compare?doc=${docs[0].id}`} size="sm" variant="outline">
            <RefreshCw className="size-3.5" /> {t('tools.run')}
          </ButtonLink>
        </div>
      </div>
      {job?.result?.page_summary && (
        <Card className="p-3">
          <div className="flex flex-wrap items-center gap-3 text-xs">
            <span className="font-medium">{t('compare.changedPages')}</span>
            <Badge tone="warning">
              {job.result.page_summary.changed_pages.length}
            </Badge>
            <Badge tone="success">
              {job.result.page_summary.unchanged_pages} unchanged
            </Badge>
            <Badge>
              +{job.result.page_summary.added_pages.length} / −
              {job.result.page_summary.removed_pages.length} pages
            </Badge>
            {job.result.visual_summary && (
              <Badge tone="info">
                visual: {job.result.visual_summary.changed} changed ·{' '}
                {job.result.visual_summary.unchanged} unchanged
              </Badge>
            )}
            {job.result.visual_summary?.truncated && (
              <Badge tone="warning">{t('jobs.visualPartial')}</Badge>
            )}
            <div className="flex flex-wrap gap-1">
              {[
                ...job.result.page_summary.changed_pages,
                ...job.result.page_summary.added_pages,
              ]
                .slice(0, 30)
                .map((number) => (
                  <Button
                    key={number}
                    variant="ghost"
                    size="sm"
                    onClick={() => {
                      setPage(number);
                      if (mode === 'side') {
                        document
                          .getElementById(`left-page-${number}`)
                          ?.scrollIntoView({ behavior: 'smooth', block: 'start' });
                      }
                    }}
                  >
                    {number}
                  </Button>
                ))}
            </div>
          </div>
          {job.result.visual_error && (
            <p className="mt-2 text-xs text-warn">
              Visual comparison unavailable: {job.result.visual_error}
            </p>
          )}
          {!job.result.page_summary.text_available && (
            <p className="mt-2 text-xs text-warn">
              Neither document has an extractable text layer. Text comparison cannot
              establish that the pages are identical; use the visual overlay.
            </p>
          )}
        </Card>
      )}

      <div className="flex flex-wrap items-center justify-between gap-2">
        <div className="flex items-center gap-1.5">
          <Button
            variant="outline"
            size="sm"
            aria-label={t('viewer.previousPage')}
            disabled={page <= 1}
            onClick={() => setPage((value) => Math.max(1, value - 1))}
          >
            <ArrowLeft className="size-3.5" />
          </Button>
          <span className="text-xs text-muted">Page {page}</span>
          <Button
            variant="outline"
            size="sm"
            aria-label={t('viewer.nextPage')}
            disabled={page >= Math.min(docs[0].page_count, docs[1].page_count)}
            onClick={() => setPage((value) => value + 1)}
          >
            <ArrowRight className="size-3.5" />
          </Button>
        </div>
        {mode === 'overlay' && (
          <label className="flex items-center gap-2 text-xs text-muted">
            {t('compare.overlayOpacity')}
            <input
              type="range"
              min={10}
              max={90}
              value={opacity}
              onChange={(event) => setOpacity(Number(event.target.value))}
              className="w-32"
            />
          </label>
        )}
        {mode === 'slider' && (
          <label className="flex items-center gap-2 text-xs text-muted">
            Split {split}%
            <input
              type="range"
              min={0}
              max={100}
              value={split}
              onChange={(event) => setSplit(Number(event.target.value))}
              className="w-32"
            />
          </label>
        )}
      </div>

      {mode !== 'side' ? (
        <OverlayCompare
          left={docs[0]}
          right={docs[1]}
          page={page}
          width={Math.min(1000, width * 2)}
          opacity={opacity / 100}
          mode={mode}
          split={split}
          onSplitChange={setSplit}
        />
      ) : (
        <div ref={gridRef} className={cn('grid gap-3', 'lg:grid-cols-2')}>
          <ComparePane
            doc={docs[0]}
            scrollRef={leftRef}
            width={width}
            pageIdPrefix="left"
            onScroll={(ratio) => syncScroll('left', ratio)}
          />
          <ComparePane
            doc={docs[1]}
            scrollRef={rightRef}
            width={width}
            pageIdPrefix="right"
            onScroll={(ratio) => syncScroll('right', ratio)}
          />
        </div>
      )}
    </div>
  );
}
