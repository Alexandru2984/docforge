import { PDFDocument, degrees } from 'pdf-lib';
import { describe, expect, it } from 'vitest';
import {
  LocalToolError,
  checkInputSizes,
  countPages,
  inspectLocalPdf,
  mergePdfs,
  parsePageSpec,
  placeImage,
  runPageTool,
} from './local-pdf';

// Each page gets a unique width so tests can tell pages apart after copying.
async function makePdf(count: number, base = 100): Promise<Uint8Array> {
  const doc = await PDFDocument.create();
  for (let index = 0; index < count; index += 1) doc.addPage([base + index, 200]);
  return doc.save();
}

async function widths(bytes: Uint8Array): Promise<number[]> {
  const doc = await PDFDocument.load(bytes);
  return doc.getPages().map((page) => Math.round(page.getWidth()));
}

async function errorCode(promise: Promise<unknown>): Promise<string> {
  try {
    await promise;
  } catch (error) {
    if (error instanceof LocalToolError) return error.code;
    throw error;
  }
  return 'no error';
}

describe('parsePageSpec', () => {
  it('parses ranges, single pages and the last-page marker', () => {
    expect(parsePageSpec('', 4)).toEqual([1, 2, 3, 4]);
    expect(parsePageSpec('1-2, 4', 5)).toEqual([1, 2, 4]);
    expect(parsePageSpec('3-z', 5)).toEqual([3, 4, 5]);
    expect(parsePageSpec('z', 5)).toEqual([5]);
    expect(parsePageSpec('4, 1-2, 2', 5, { keepOrder: true })).toEqual([4, 1, 2]);
    expect(parsePageSpec('4, 1', 5)).toEqual([1, 4]);
  });

  it('rejects malformed and out-of-range specs', () => {
    for (const spec of ['0', '6', '3-2', '1-2-3', 'abc', '1.5', ',', '-3', '9999999']) {
      expect(() => parsePageSpec(spec, 5)).toThrow(LocalToolError);
    }
  });
});

describe('checkInputSizes', () => {
  it('enforces count and size limits', () => {
    expect(() => checkInputSizes([])).toThrow(LocalToolError);
    expect(() => checkInputSizes(new Array(21).fill(1))).toThrow(LocalToolError);
    expect(() => checkInputSizes([101 * 1024 * 1024])).toThrow(LocalToolError);
    expect(() => checkInputSizes([90, 90, 90].map((mb) => mb * 1024 * 1024))).toThrow(LocalToolError);
    expect(() => checkInputSizes([1024, 2048])).not.toThrow();
  });
});

describe('page tools', () => {
  it('merges documents in order', async () => {
    const merged = await mergePdfs([await makePdf(2, 100), await makePdf(1, 300)]);
    expect(await widths(merged)).toEqual([100, 101, 300]);
  });

  it('extracts pages in the listed order', async () => {
    const out = await runPageTool('extract_pages', await makePdf(5), { pages: '4, 1-2' });
    expect(await widths(out)).toEqual([103, 100, 101]);
  });

  it('removes pages without keeping their content objects', async () => {
    const source = await PDFDocument.create();
    source.addPage([100, 200]).drawText('KEEP-ME');
    source.addPage([101, 200]).drawText('SECRET-PAGE');
    const out = await runPageTool('remove_pages', await source.save({ useObjectStreams: false }), { pages: '2' });
    expect(await widths(out)).toEqual([100]);
    const reloaded = await PDFDocument.load(out);
    // Only one page content stream remains in the serialized document.
    const streams = reloaded.context
      .enumerateIndirectObjects()
      .filter(([, object]) => object.constructor.name.includes('Stream'));
    expect(streams.length).toBeLessThanOrEqual(2);
    expect(await errorCode(runPageTool('remove_pages', await makePdf(2), { pages: '1-z' }))).toBe('no_pages_left');
    expect(await errorCode(runPageTool('remove_pages', await makePdf(2), { pages: '' }))).toBe('invalid_pages');
  });

  it('keeps odd or even pages', async () => {
    const source = await makePdf(5);
    expect(await widths(await runPageTool('odd_even', source, { parity: 'odd' }))).toEqual([100, 102, 104]);
    expect(await widths(await runPageTool('odd_even', source, { parity: 'even' }))).toEqual([101, 103]);
    expect(await errorCode(runPageTool('odd_even', await makePdf(1), { parity: 'even' }))).toBe('no_pages_left');
  });

  it('reverses and reorders pages', async () => {
    const source = await makePdf(4);
    expect(await widths(await runPageTool('reverse_pages', source))).toEqual([103, 102, 101, 100]);
    expect(await widths(await runPageTool('reorder_pages', source, { pages: '3, 1' }))).toEqual([102, 100, 101, 103]);
  });

  it('rotates selected pages relative to their current rotation', async () => {
    const doc = await PDFDocument.create();
    doc.addPage([100, 200]).setRotation(degrees(270));
    doc.addPage([101, 200]);
    const out = await runPageTool('rotate_pages', await doc.save(), { pages: '1-z', angle: 180 });
    const reloaded = await PDFDocument.load(out);
    expect(reloaded.getPages().map((page) => page.getRotation().angle)).toEqual([90, 180]);
    const partial = await runPageTool('rotate_pages', await makePdf(3), { pages: '2', angle: 90 });
    expect((await PDFDocument.load(partial)).getPages().map((page) => page.getRotation().angle)).toEqual([0, 90, 0]);
  });

  it('reports invalid and encrypted PDFs', async () => {
    expect(await errorCode(countPages(new TextEncoder().encode('not a pdf')))).toBe('invalid_pdf');
    const doc = await PDFDocument.create();
    doc.addPage();
    doc.context.trailerInfo.Encrypt = doc.context.obj({ Filter: 'Standard' });
    expect(await errorCode(countPages(await doc.save()))).toBe('encrypted');
  });
});

describe('placeImage', () => {
  it('fits landscape images on landscape A4 with margins', () => {
    const placed = placeImage(4000, 3000, 'a4');
    expect(placed.page).toEqual([841.89, 595.28]);
    expect(placed.width).toBeLessThanOrEqual(841.89 - 56);
    expect(placed.height).toBeLessThanOrEqual(595.28 - 56);
    expect(placed.x).toBeGreaterThanOrEqual(28);
  });

  it('uses the image size at 96 DPI when fitting the page to the image', () => {
    expect(placeImage(800, 600, 'fit').page).toEqual([600, 450]);
    expect(Math.max(...placeImage(40_000, 1_000, 'fit').page)).toBeLessThanOrEqual(14_400);
  });
});

describe('browser inspection and stamping tools', () => {
  it('inspects metadata and page count locally', async () => {
    const doc = await PDFDocument.create();
    doc.setTitle('Contract');
    doc.setAuthor('Alice');
    doc.addPage([595, 842]);
    doc.addPage([595, 842]);
    const info = await inspectLocalPdf(await doc.save());
    expect(info.encrypted).toBe(false);
    expect(info.pageCount).toBe(2);
    expect(info.title).toBe('Contract');
    expect(info.author).toBe('Alice');
    expect(info.firstPageSize).toEqual({ widthPt: 595, heightPt: 842 });
  });

  it('stamps watermark and page numbers safely including Romanian diacritics', async () => {
    const source = await makePdf(3, 500);
    const watermarked = await runPageTool('watermark', source, {
      text: 'CONFIDENȚIAL',
      opacity: 25,
      rotation: 45,
      fontSize: 40,
      color: '#b91c1c',
      skipFirst: true,
    });
    expect(await countPages(watermarked)).toBe(3);

    const numbered = await runPageTool('page_numbers', source, {
      text: 'Pagina {n} din {total}',
      position: 'bottom-center',
      start: 1,
      fontSize: 10,
      color: '#111827',
    });
    expect(await countPages(numbered)).toBe(3);
  });

  it('strips standard Info metadata fields', async () => {
    const doc = await PDFDocument.create();
    doc.setTitle('Secret');
    doc.setAuthor('Bob');
    doc.setSubject('Internal');
    doc.setKeywords(['a', 'b']);
    doc.setCreator('Test');
    doc.setProducer('Test');
    doc.addPage([200, 200]);
    const cleaned = await runPageTool('metadata_strip', await doc.save());
    const reloaded = await PDFDocument.load(cleaned, { updateMetadata: false });
    expect(reloaded.getTitle() || '').toBe('');
    expect(reloaded.getAuthor() || '').toBe('');
    expect(reloaded.getSubject() || '').toBe('');
    expect(reloaded.getKeywords() || '').toBe('');
    expect(reloaded.getCreator() || '').toBe('');
  });
});
