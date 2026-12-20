import { useEffect, useRef, useState, type RefObject } from 'react';
import { Link, useParams, useSearchParams } from 'react-router-dom';
import { ArrowLeft, ArrowRight, Columns2, Layers, RefreshCw } from 'lucide-react';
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
}: {
  left: Doc;
  right: Doc;
  page: number;
  width: number;
  opacity: number;
}) {
  const { t } = useI18n();
  const [leftPdf, setLeftPdf] = useState<PDFDocumentProxy | null>(null);
  const [rightPdf, setRightPdf] = useState<PDFDocumentProxy | null>(null);
  const [overlayError, setOverlayError] = useState('');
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
        Overlay is available for pages present in both documents (1–{pageCount}).
      </Alert>
    );
  }
  return (
    <div className="rounded-xl border border-line bg-surface p-3">
      <div className="relative mx-auto max-w-full" style={{ width: Math.max(200, width - 40) }}>
        <ComparePageCanvas
          pdf={leftPdf}
          pageNumber={page}
          width={Math.max(200, width - 40)}
        />
        <div className="pointer-events-none absolute inset-0" style={{ opacity }}>
          <ComparePageCanvas
            pdf={rightPdf}
            pageNumber={page}
            width={Math.max(200, width - 40)}
          />
        </div>
      </div>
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
  const [mode, setMode] = useState<'side' | 'overlay'>('side');
  const [opacity, setOpacity] = useState(50);
  const [page, setPage] = useState(1);
  const [params] = useSearchParams();
  const [job, setJob] = useState<Job | null>(null);
  const leftRef = useRef<HTMLDivElement>(null);
  const rightRef = useRef<HTMLDivElement>(null);
  const syncing = useRef(false);
  const gridRef = useRef<HTMLDivElement>(null);
  usePageMeta({ title: 'Compare — DocForge', noindex: true });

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
            <Columns2 className="size-3.5" /> Side by side
          </Button>
          <Button variant={mode === 'overlay' ? 'secondary' : 'outline'} size="sm" onClick={() => setMode('overlay')}>
            <Layers className="size-3.5" /> Overlay
          </Button>
          <Button variant={sync ? 'secondary' : 'outline'} size="sm" onClick={() => setSync(!sync)} aria-pressed={sync}>
            Sync scroll
          </Button>
          <ButtonLink to={`/app/tools/compare?doc=${docs[0].id}`} size="sm" variant="outline">
            <RefreshCw className="size-3.5" /> {t('tools.run')}
          </ButtonLink>
        </div>
      </div>
      {job?.result?.page_summary && (
        <Card className="p-3">
          <div className="flex flex-wrap items-center gap-3 text-xs">
            <span className="font-medium">Changed pages</span>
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
            Overlay opacity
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
      </div>

      {mode === 'overlay' ? (
        <OverlayCompare
          left={docs[0]}
          right={docs[1]}
          page={page}
          width={width * 2}
          opacity={opacity / 100}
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
