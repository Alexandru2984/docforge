import { useEffect, useRef, useState } from 'react';
import type { PDFDocumentProxy, RenderTask } from 'pdfjs-dist';

export function PdfPageCanvas({
  pdf,
  pageNumber,
  scale,
  onSize,
  className,
}: {
  pdf: PDFDocumentProxy;
  pageNumber: number;
  scale: number;
  onSize?: (size: { width: number; height: number }) => void;
  className?: string;
}) {
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const onSizeRef = useRef(onSize);
  useEffect(() => {
    onSizeRef.current = onSize;
  }, [onSize]);
  useEffect(() => {
    let cancelled = false;
    let task: RenderTask | undefined;
    const canvas = canvasRef.current;
    if (!canvas) return;
    void (async () => {
      const page = await pdf.getPage(pageNumber);
      if (cancelled) return;
      const viewport = page.getViewport({ scale });
      const ratio = Math.min(window.devicePixelRatio || 1, 2);
      canvas.width = Math.floor(viewport.width * ratio);
      canvas.height = Math.floor(viewport.height * ratio);
      canvas.style.width = `${viewport.width}px`;
      canvas.style.height = `${viewport.height}px`;
      onSizeRef.current?.({ width: viewport.width, height: viewport.height });
      const context = canvas.getContext('2d');
      if (!context) return;
      task = page.render({
        canvas,
        canvasContext: context,
        viewport,
        transform: ratio === 1 ? undefined : [ratio, 0, 0, ratio, 0, 0],
      });
      await task.promise;
    })().catch(() => undefined);
    return () => {
      cancelled = true;
      task?.cancel();
      canvas.width = 0;
      canvas.height = 0;
    };
  }, [pdf, pageNumber, scale]);
  return (
    <canvas
      ref={canvasRef}
      className={className ?? 'pointer-events-none block max-w-full'}
    />
  );
}

export function PdfPageThumb({
  pdf,
  pageNumber,
  scale = 0.16,
}: {
  pdf: PDFDocumentProxy;
  pageNumber: number;
  scale?: number;
}) {
  const [visible, setVisible] = useState(false);
  const [aspectRatio, setAspectRatio] = useState(3 / 4);
  const ref = useRef<HTMLDivElement>(null);
  useEffect(() => {
    const node = ref.current;
    if (!node) return;
    const observer = new IntersectionObserver(
      ([entry]) => setVisible(entry.isIntersecting),
      { rootMargin: '300px' },
    );
    observer.observe(node);
    return () => observer.disconnect();
  }, []);
  return (
    <div ref={ref} className="w-full">
      {visible ? (
        <PdfPageCanvas pdf={pdf} pageNumber={pageNumber} scale={scale}
          onSize={({ width, height }) => setAspectRatio(width / height)} />
      ) : (
        <div className="w-full rounded border border-line bg-surface-2"
          style={{ aspectRatio }} />
      )}
    </div>
  );
}
