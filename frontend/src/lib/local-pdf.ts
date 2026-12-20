/**
 * In-browser PDF operations for public tool pages.
 *
 * Files handled here never leave the visitor's device. pdf-lib is imported
 * dynamically so it is only downloaded when a visitor actually uses a tool.
 *
 * Operations that drop pages copy the kept pages into a new document instead
 * of deleting them in place: pdf-lib serializes every object it has loaded,
 * so an in-place deletion would leave the removed page content in the file.
 */
import type { PDFDocument } from 'pdf-lib';

export const LOCAL_TOOL_KINDS = [
  'merge',
  'extract_pages',
  'remove_pages',
  'rotate_pages',
  'reverse_pages',
  'reorder_pages',
  'odd_even',
  'images_to_pdf',
  'watermark',
  'page_numbers',
  'metadata_strip',
] as const;

export type LocalToolKind = (typeof LOCAL_TOOL_KINDS)[number];

export function isLocalToolKind(kind: string): kind is LocalToolKind {
  return (LOCAL_TOOL_KINDS as readonly string[]).includes(kind);
}

export const LOCAL_LIMITS = {
  maxFileBytes: 100 * 1024 * 1024,
  maxTotalBytes: 250 * 1024 * 1024,
  maxFiles: 20,
  maxImages: 50,
  maxImagePixels: 40_000_000,
} as const;

export type LocalToolErrorCode =
  | 'invalid_pages'
  | 'encrypted'
  | 'invalid_pdf'
  | 'too_large'
  | 'too_many_files'
  | 'no_pages_left'
  | 'unsupported_image'
  | 'missing_input';

export class LocalToolError extends Error {
  constructor(public readonly code: LocalToolErrorCode) {
    super(code);
    this.name = 'LocalToolError';
  }
}

/**
 * Parses the page syntax used by the server tools ("1-3, 5, 8-z", where "z"
 * is the last page) into 1-based page numbers. Empty input selects every page.
 * Duplicates are dropped; `keepOrder` preserves the order in which pages are
 * listed, otherwise the result is sorted.
 */
export function parsePageSpec(
  spec: string,
  count: number,
  options: { keepOrder?: boolean } = {},
): number[] {
  const value = spec.trim().toLowerCase();
  if (!value || value === 'all') return Array.from({ length: count }, (_, index) => index + 1);
  const toPage = (token: string): number => {
    if (token === 'z') return count;
    if (!/^\d{1,6}$/.test(token)) throw new LocalToolError('invalid_pages');
    return Number(token);
  };
  const pages: number[] = [];
  const seen = new Set<number>();
  for (const raw of value.split(',')) {
    const token = raw.replace(/\s+/g, '');
    if (!token) continue;
    const range = token.split('-');
    if (range.length > 2) throw new LocalToolError('invalid_pages');
    const first = toPage(range[0]);
    const last = range.length === 2 ? toPage(range[1]) : first;
    if (first < 1 || last > count || first > last) throw new LocalToolError('invalid_pages');
    for (let page = first; page <= last; page += 1) {
      if (!seen.has(page)) {
        seen.add(page);
        pages.push(page);
      }
    }
  }
  if (!pages.length) throw new LocalToolError('invalid_pages');
  return options.keepOrder ? pages : pages.sort((a, b) => a - b);
}

export function checkInputSizes(sizes: number[], maxFiles: number = LOCAL_LIMITS.maxFiles): void {
  if (!sizes.length) throw new LocalToolError('missing_input');
  if (sizes.length > maxFiles) throw new LocalToolError('too_many_files');
  if (sizes.some((size) => size > LOCAL_LIMITS.maxFileBytes)) throw new LocalToolError('too_large');
  if (sizes.reduce((sum, size) => sum + size, 0) > LOCAL_LIMITS.maxTotalBytes) {
    throw new LocalToolError('too_large');
  }
}

const loadLib = () => import('pdf-lib');

export async function loadPdf(bytes: Uint8Array): Promise<PDFDocument> {
  const lib = await loadLib();
  try {
    return await lib.PDFDocument.load(bytes, { updateMetadata: false });
  } catch (error) {
    // pdf-lib is compiled to ES5, so `instanceof EncryptedPDFError` is false
    // for its own errors; the message is the reliable signal.
    if (error instanceof Error && /is encrypted/i.test(error.message)) {
      throw new LocalToolError('encrypted');
    }
    throw new LocalToolError('invalid_pdf');
  }
}

export async function countPages(bytes: Uint8Array): Promise<number> {
  return (await loadPdf(bytes)).getPageCount();
}

export interface LocalPdfInspection {
  pageCount: number;
  encrypted: boolean;
  title?: string;
  author?: string;
  subject?: string;
  keywords?: string;
  creator?: string;
  producer?: string;
  firstPageSize?: { widthPt: number; heightPt: number };
}

export async function inspectLocalPdf(bytes: Uint8Array): Promise<LocalPdfInspection> {
  try {
    const doc = await loadPdf(bytes);
    const pageCount = doc.getPageCount();
    const first = pageCount > 0 ? doc.getPage(0).getSize() : undefined;
    return {
      pageCount,
      encrypted: false,
      title: doc.getTitle() || undefined,
      author: doc.getAuthor() || undefined,
      subject: doc.getSubject() || undefined,
      keywords: doc.getKeywords() || undefined,
      creator: doc.getCreator() || undefined,
      producer: doc.getProducer() || undefined,
      firstPageSize: first ? { widthPt: Math.round(first.width), heightPt: Math.round(first.height) } : undefined,
    };
  } catch (error) {
    if (error instanceof LocalToolError && error.code === 'encrypted') {
      return { pageCount: 0, encrypted: true };
    }
    throw error;
  }
}

function parseHexRgb(hex: string | undefined, fallback: [number, number, number]): [number, number, number] {
  if (!hex || !/^#?[0-9a-fA-F]{6}$/.test(hex.trim())) return fallback;
  const clean = hex.trim().replace(/^#/, '');
  return [
    parseInt(clean.slice(0, 2), 16) / 255,
    parseInt(clean.slice(2, 4), 16) / 255,
    parseInt(clean.slice(4, 6), 16) / 255,
  ];
}

function sanitizePdfWinAnsi(text: string): string {
  // Standard PDF Helvetica supports WinAnsi/Latin-1; transliterate Romanian
  // diacritics so browser-side stamping never throws encoding errors.
  return text
    .replace(/[ăâ]/g, 'a')
    .replace(/[ĂÂ]/g, 'A')
    .replace(/î/g, 'i')
    .replace(/Î/g, 'I')
    .replace(/[șş]/g, 's')
    .replace(/[ȘŞ]/g, 'S')
    .replace(/[țţ]/g, 't')
    .replace(/[ȚŢ]/g, 'T')
    .replace(/[^\x20-\x7E\xA0-\xFF]/g, '');
}

async function createOutput(): Promise<PDFDocument> {
  const lib = await loadLib();
  const doc = await lib.PDFDocument.create();
  doc.setProducer('DocForge');
  doc.setCreator('DocForge in-browser tools');
  return doc;
}

/** Copies the given 0-based page indices, in order, into a new document. */
async function copyPages(source: PDFDocument, indices: number[]): Promise<Uint8Array> {
  if (!indices.length) throw new LocalToolError('no_pages_left');
  const output = await createOutput();
  const pages = await output.copyPages(source, indices);
  for (const page of pages) output.addPage(page);
  return output.save();
}

export async function mergePdfs(files: Uint8Array[]): Promise<Uint8Array> {
  if (files.length < 2) throw new LocalToolError('missing_input');
  const output = await createOutput();
  for (const bytes of files) {
    const source = await loadPdf(bytes);
    const pages = await output.copyPages(source, source.getPageIndices());
    for (const page of pages) output.addPage(page);
  }
  return output.save();
}

export interface PageToolOptions {
  pages?: string;
  angle?: 90 | 180 | 270;
  parity?: 'odd' | 'even';
  text?: string;
  opacity?: number;
  rotation?: number;
  fontSize?: number;
  color?: string;
  position?: 'bottom-center' | 'bottom-left' | 'bottom-right' | 'top-center' | 'top-left' | 'top-right';
  start?: number;
  skipFirst?: boolean;
}

export async function runPageTool(
  kind: Exclude<LocalToolKind, 'merge' | 'images_to_pdf'>,
  bytes: Uint8Array,
  options: PageToolOptions = {},
): Promise<Uint8Array> {
  const source = await loadPdf(bytes);
  const count = source.getPageCount();
  const all = source.getPageIndices();
  switch (kind) {
    case 'extract_pages':
      return copyPages(source, parsePageSpec(options.pages ?? '', count, { keepOrder: true }).map((page) => page - 1));
    case 'remove_pages': {
      if (!options.pages?.trim()) throw new LocalToolError('invalid_pages');
      const removed = new Set(parsePageSpec(options.pages, count));
      return copyPages(source, all.filter((index) => !removed.has(index + 1)));
    }
    case 'odd_even': {
      const remainder = options.parity === 'even' ? 1 : 0;
      return copyPages(source, all.filter((index) => index % 2 === remainder));
    }
    case 'reverse_pages':
      return copyPages(source, [...all].reverse());
    case 'reorder_pages': {
      if (!options.pages?.trim()) throw new LocalToolError('invalid_pages');
      // Listed pages come first in the given order; the rest keep their order.
      const listed = parsePageSpec(options.pages, count, { keepOrder: true }).map((page) => page - 1);
      const listedSet = new Set(listed);
      return copyPages(source, [...listed, ...all.filter((index) => !listedSet.has(index))]);
    }
    case 'rotate_pages': {
      // Rotation changes no content, so the original document is kept intact.
      const lib = await loadLib();
      const delta = options.angle ?? 90;
      for (const page of parsePageSpec(options.pages ?? '', count)) {
        const target = source.getPage(page - 1);
        const current = ((target.getRotation().angle % 360) + 360) % 360;
        target.setRotation(lib.degrees((current + delta) % 360));
      }
      return source.save();
    }
    case 'watermark': {
      const lib = await loadLib();
      const font = await source.embedFont(lib.StandardFonts.HelveticaBold);
      const text = sanitizePdfWinAnsi((options.text ?? 'CONFIDENTIAL').trim() || 'CONFIDENTIAL');
      const fontSize = Math.min(200, Math.max(8, Number(options.fontSize ?? 48)));
      const opacity = Math.min(1, Math.max(0.05, Number(options.opacity ?? 20) / 100));
      const angleDeg = Math.min(90, Math.max(-90, Number(options.rotation ?? 45)));
      const [r, g, b] = parseHexRgb(options.color, [0.42, 0.45, 0.5]);
      const targets = parsePageSpec(options.pages ?? '', count);
      for (const pageNumber of targets) {
        if (options.skipFirst && pageNumber === 1) continue;
        const page = source.getPage(pageNumber - 1);
        const { width, height } = page.getSize();
        const textWidth = font.widthOfTextAtSize(text, fontSize);
        const rad = (angleDeg * Math.PI) / 180;
        const x = width / 2 - (textWidth / 2) * Math.cos(rad);
        const y = height / 2 - (textWidth / 2) * Math.sin(rad);
        page.drawText(text, {
          x,
          y,
          size: fontSize,
          font,
          color: lib.rgb(r, g, b),
          opacity,
          rotate: lib.degrees(angleDeg),
        });
      }
      return source.save();
    }
    case 'page_numbers': {
      const lib = await loadLib();
      const font = await source.embedFont(lib.StandardFonts.Helvetica);
      const template = (options.text ?? 'Page {n} of {total}').trim() || '{n} / {total}';
      const fontSize = Math.min(72, Math.max(6, Number(options.fontSize ?? 10)));
      const start = Math.max(0, Math.round(Number(options.start ?? 1)));
      const position = options.position ?? 'bottom-center';
      const [r, g, b] = parseHexRgb(options.color, [0.22, 0.25, 0.32]);
      const targets = parsePageSpec(options.pages ?? '', count);
      const margin = 24;
      for (const pageNumber of targets) {
        if (options.skipFirst && pageNumber === 1) continue;
        const page = source.getPage(pageNumber - 1);
        const { width, height } = page.getSize();
        const label = sanitizePdfWinAnsi(
          template
            .replaceAll('{n}', String(start + pageNumber - 1))
            .replaceAll('{total}', String(start + count - 1)),
        );
        const tw = font.widthOfTextAtSize(label, fontSize);
        const x = position.endsWith('left')
          ? margin
          : position.endsWith('right')
            ? Math.max(margin, width - tw - margin)
            : Math.max(margin, (width - tw) / 2);
        const y = position.startsWith('top') ? height - margin - fontSize : margin;
        page.drawText(label, {
          x,
          y,
          size: fontSize,
          font,
          color: lib.rgb(r, g, b),
        });
      }
      return source.save();
    }
    case 'metadata_strip': {
      source.setTitle('');
      source.setAuthor('');
      source.setSubject('');
      source.setKeywords([]);
      source.setCreator('');
      source.setProducer('');
      try {
        const lib = await loadLib();
        source.catalog.delete(lib.PDFName.of('Metadata'));
      } catch {
        // Best-effort XMP removal.
      }
      return source.save();
    }
  }
}

export type PageSize = 'a4' | 'letter' | 'fit';

const PAGE_SIZES: Record<Exclude<PageSize, 'fit'>, [number, number]> = {
  a4: [595.28, 841.89],
  letter: [612, 792],
};

/**
 * Computes the page size and image placement in PDF points. Fixed paper sizes
 * follow the image orientation and keep a margin; "fit" uses the image size
 * at 96 DPI, bounded by the 200-inch PDF page limit.
 */
export function placeImage(
  width: number,
  height: number,
  size: PageSize,
): { page: [number, number]; x: number; y: number; width: number; height: number } {
  if (size === 'fit') {
    const scale = Math.min(0.75, 14_400 / Math.max(width, height));
    const w = width * scale;
    const h = height * scale;
    return { page: [w, h], x: 0, y: 0, width: w, height: h };
  }
  const [short, long] = PAGE_SIZES[size];
  const page: [number, number] = width > height ? [long, short] : [short, long];
  const margin = 28;
  const scale = Math.min((page[0] - margin * 2) / width, (page[1] - margin * 2) / height);
  const w = width * scale;
  const h = height * scale;
  return { page, x: (page[0] - w) / 2, y: (page[1] - h) / 2, width: w, height: h };
}

/**
 * Re-encodes an image through a canvas so EXIF orientation is applied and
 * WebP/GIF/BMP inputs become formats PDF can embed. PNG stays lossless.
 */
async function rasterize(file: Blob): Promise<{ bytes: Uint8Array; png: boolean; width: number; height: number }> {
  let bitmap: ImageBitmap;
  const png = file.type === 'image/png';
  try {
    bitmap = await createImageBitmap(file, { imageOrientation: 'from-image' });
  } catch {
    throw new LocalToolError('unsupported_image');
  }
  try {
    if (!bitmap.width || !bitmap.height) throw new LocalToolError('unsupported_image');
    const maxEdge = 12_000;
    const edgeScale = Math.min(1, maxEdge / Math.max(bitmap.width, bitmap.height));
    const pixelScale = Math.min(
      1,
      Math.sqrt(LOCAL_LIMITS.maxImagePixels / Math.max(1, bitmap.width * bitmap.height)),
    );
    const scale = Math.min(edgeScale, pixelScale);
    const width = Math.max(1, Math.round(bitmap.width * scale));
    const height = Math.max(1, Math.round(bitmap.height * scale));
    const canvas = document.createElement('canvas');
    canvas.width = width;
    canvas.height = height;
    const context = canvas.getContext('2d');
    if (!context) throw new LocalToolError('unsupported_image');
    if (!png) {
      context.fillStyle = '#ffffff';
      context.fillRect(0, 0, width, height);
    }
    context.drawImage(bitmap, 0, 0, width, height);
    const blob = await new Promise<Blob | null>((resolve) =>
      canvas.toBlob(resolve, png ? 'image/png' : 'image/jpeg', 0.92),
    );
    canvas.width = 0;
    canvas.height = 0;
    if (!blob) throw new LocalToolError('unsupported_image');
    return { bytes: new Uint8Array(await blob.arrayBuffer()), png, width, height };
  } finally {
    bitmap.close();
  }
}

export async function imagesToPdf(files: Blob[], size: PageSize): Promise<Uint8Array> {
  checkInputSizes(files.map((file) => file.size), LOCAL_LIMITS.maxImages);
  const output = await createOutput();
  for (const file of files) {
    const image = await rasterize(file);
    const embedded = image.png ? await output.embedPng(image.bytes) : await output.embedJpg(image.bytes);
    const placement = placeImage(image.width, image.height, size);
    const page = output.addPage(placement.page);
    page.drawImage(embedded, {
      x: placement.x,
      y: placement.y,
      width: placement.width,
      height: placement.height,
    });
  }
  return output.save();
}

export function outputName(kind: LocalToolKind, firstName: string): string {
  const base = (firstName.replace(/\.[^.]+$/, '') || 'document').slice(0, 80);
  const suffix: Record<LocalToolKind, string> = {
    merge: 'merged',
    extract_pages: 'extracted',
    remove_pages: 'trimmed',
    rotate_pages: 'rotated',
    reverse_pages: 'reversed',
    reorder_pages: 'reordered',
    odd_even: 'pages',
    images_to_pdf: 'images',
    watermark: 'watermarked',
    page_numbers: 'numbered',
    metadata_strip: 'clean-metadata',
  };
  return `${base}-${suffix[kind]}.pdf`;
}
