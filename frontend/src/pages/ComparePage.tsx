import { useEffect, useRef, useState, type RefObject } from 'react';
import { Link, useParams } from 'react-router-dom';
import { ArrowLeft, Columns2, RefreshCw } from 'lucide-react';
import type { PDFDocumentProxy } from 'pdfjs-dist';
import { api } from '@/lib/api';
import { useI18n, errorMessage } from '@/lib/i18n';
import { usePageMeta } from '@/lib/hooks';
import { openPdf } from '@/lib/pdf';
import type { Doc } from '@/lib/types';
import { Alert, Badge, Button, ButtonLink, Spinner } from '@/components/ui';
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
      (entries) => entries.some((entry) => entry.isIntersecting) && setVisible(true),
      { rootMargin: '600px' },
    );
    observer.observe(node);
    return () => observer.disconnect();
  }, []);

  useEffect(() => {
    if (!visible || width <= 0) return;
    let cancelled = false;
    (async () => {
      const page = await pdf.getPage(pageNumber);
      if (cancelled || !canvasRef.current) return;
      const base = page.getViewport({ scale: 1 });
      const scale = width / Math.max(1, base.width);
      const viewport = page.getViewport({ scale });
      setHeight(viewport.height);
      const ratio = Math.min(window.devicePixelRatio || 1, 2);
      const canvas = canvasRef.current;
      canvas.width = Math.floor(viewport.width * ratio);
      canvas.height = Math.floor(viewport.height * ratio);
      canvas.style.width = `${viewport.width}px`;
      canvas.style.height = `${viewport.height}px`;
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
}: {
  doc: Doc;
  scrollRef: RefObject<HTMLDivElement | null>;
  onScroll: (ratio: number) => void;
  width: number;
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
              <ComparePageCanvas
                key={index + 1}
                pdf={pdf}
                pageNumber={index + 1}
                width={Math.max(200, width - 28)}
              />
            ))}
          </div>
        )}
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
  const leftRef = useRef<HTMLDivElement>(null);
  const rightRef = useRef<HTMLDivElement>(null);
  const syncing = useRef(false);
  const gridRef = useRef<HTMLDivElement>(null);
  usePageMeta({ title: 'Compare — DocForge', noindex: true });

  useEffect(() => {
    Promise.all([api<Doc>(`/documents/${left}`), api<Doc>(`/documents/${right}`)])
      .then(([a, b]) => setDocs([a, b]))
      .catch((reason) => setError(errorMessage(t, reason)));
  }, [left, right, t]);

  useEffect(() => {
    const node = gridRef.current;
    if (!node) return;
    const observer = new ResizeObserver((entries) => {
      const rect = entries[0]?.contentRect;
      if (rect) setWidth(rect.width / 2);
    });
    observer.observe(node);
    return () => observer.disconnect();
  }, []);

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
        <div className="flex gap-2">
          <Button variant={sync ? 'secondary' : 'outline'} size="sm" onClick={() => setSync(!sync)}>
            <Columns2 className="size-3.5" /> {t('viewer.continuous')}
          </Button>
          <ButtonLink to={`/app/tools/compare?doc=${docs[0].id}`} size="sm" variant="outline">
            <RefreshCw className="size-3.5" /> {t('tools.run')}
          </ButtonLink>
        </div>
      </div>
      <div ref={gridRef} className={cn('grid gap-3', 'lg:grid-cols-2')}>
        <ComparePane
          doc={docs[0]}
          scrollRef={leftRef}
          width={width}
          onScroll={(ratio) => syncScroll('left', ratio)}
        />
        <ComparePane
          doc={docs[1]}
          scrollRef={rightRef}
          width={width}
          onScroll={(ratio) => syncScroll('right', ratio)}
        />
      </div>
    </div>
  );
}
