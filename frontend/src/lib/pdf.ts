import * as pdfjsLib from 'pdfjs-dist';
import workerUrl from 'pdfjs-dist/build/pdf.worker.min.mjs?url';

pdfjsLib.GlobalWorkerOptions.workerSrc = workerUrl;

export { pdfjsLib };

export interface OpenPdfOptions {
  password?: string;
  onPassword?: (update: (password: string) => void, reason: number) => void;
}

export function openPdf(url: string, options: OpenPdfOptions = {}) {
  let sameOrigin = true;
  try {
    sameOrigin = new URL(url, window.location.origin).origin === window.location.origin;
  } catch {
    sameOrigin = false;
  }
  const task = pdfjsLib.getDocument({
    url,
    withCredentials: sameOrigin,
    password: options.password,
    cMapUrl: '/pdfjs/cmaps/',
    cMapPacked: true,
    standardFontDataUrl: '/pdfjs/standard_fonts/',
    wasmUrl: '/pdfjs/wasm/',
    useSystemFonts: false,
  });
  if (options.onPassword) {
    task.onPassword = (update: (password: string) => void, reason: number) =>
      options.onPassword?.(update, reason);
  }
  return task;
}

export async function renderPageToCanvas(
  page: pdfjsLib.PDFPageProxy,
  canvas: HTMLCanvasElement,
  scale: number,
  rotation = 0,
): Promise<{ width: number; height: number }> {
  const viewport = page.getViewport({ scale, rotation });
  const ratio = Math.min(window.devicePixelRatio || 1, 2);
  canvas.width = Math.floor(viewport.width * ratio);
  canvas.height = Math.floor(viewport.height * ratio);
  canvas.style.width = `${Math.floor(viewport.width)}px`;
  canvas.style.height = `${Math.floor(viewport.height)}px`;
  const context = canvas.getContext('2d');
  if (!context) throw new Error('Canvas is unavailable');
  const task = page.render({
    canvas,
    canvasContext: context,
    viewport,
    transform: ratio === 1 ? undefined : [ratio, 0, 0, ratio, 0, 0],
  });
  await task.promise;
  return { width: viewport.width, height: viewport.height };
}

export async function fileToDataUrl(file: File): Promise<string> {
  return new Promise((resolve, reject) => {
    const reader = new FileReader();
    reader.onload = () => resolve(String(reader.result));
    reader.onerror = () => reject(reader.error);
    reader.readAsDataURL(file);
  });
}

export function pageTextItemsToHighlights(
  textContent: { items: Array<Record<string, unknown>> },
  viewport: { transform: number[]; width: number; height: number },
  query: string,
): Array<{ left: number; top: number; width: number; height: number }> {
  const needle = query.trim().toLowerCase();
  if (!needle) return [];
  const highlights: Array<{
    left: number;
    top: number;
    width: number;
    height: number;
  }> = [];
  for (const raw of textContent.items) {
    const item = raw as {
      str?: string;
      transform?: number[];
      width?: number;
      height?: number;
    };
    if (!item.str || !item.transform) continue;
    const haystack = item.str.toLowerCase();
    let start = 0;
    while (start < haystack.length) {
      const index = haystack.indexOf(needle, start);
      if (index < 0) break;
      const before = haystack.slice(0, index).length;
      const ratio = item.str.length
        ? pdfjsLib.Util.transform(viewport.transform, item.transform)
        : null;
      if (ratio) {
        const fontHeight = Math.hypot(ratio[2] ?? 0, ratio[3] ?? 0);
        const width = (item.width ?? 0) * (viewport.width / 1000);
        const offset = (index / Math.max(1, item.str.length)) * width;
        highlights.push({
          left: ratio[4] + offset,
          top: ratio[5] - fontHeight,
          width: Math.max(4, (needle.length / Math.max(1, item.str.length)) * width),
          height: fontHeight,
        });
      }
      start = index + needle.length;
      if (before < 0) break;
    }
  }
  return highlights;
}
