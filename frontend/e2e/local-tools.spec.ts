import { expect, test } from '@playwright/test';
import { readFile } from 'node:fs/promises';
import { PDFDocument } from 'pdf-lib';

async function samplePdf(pages: number, base: number): Promise<Buffer> {
  const doc = await PDFDocument.create();
  for (let index = 0; index < pages; index += 1) doc.addPage([base + index, 300]);
  return Buffer.from(await doc.save());
}

test.describe('In-browser tools', () => {
  test.use({ storageState: { cookies: [], origins: [] } });

  test('merge runs locally without uploading files', async ({ page }) => {
    const uploads: string[] = [];
    page.on('request', (request) => {
      if (request.method() !== 'GET' && request.method() !== 'HEAD') uploads.push(request.url());
    });
    await page.goto('/tools/merge-pdf');
    const panel = page.locator('#try-in-browser');
    await panel.locator('input[type=file]').setInputFiles([
      { name: 'first.pdf', mimeType: 'application/pdf', buffer: await samplePdf(2, 100) },
      { name: 'second.pdf', mimeType: 'application/pdf', buffer: await samplePdf(1, 200) },
    ]);
    await expect(panel.getByText(/2 pages|2 pagini/)).toBeVisible();
    await panel.getByRole('button', { name: /move second\.pdf up|mută second\.pdf mai sus/i }).click();
    const [download] = await Promise.all([
      page.waitForEvent('download'),
      panel.getByRole('button', { name: /process and download|procesează și descarcă/i }).click(),
    ]);
    expect(download.suggestedFilename()).toBe('second-merged.pdf');
    const merged = await PDFDocument.load(await readFile(await download.path()));
    expect(merged.getPages().map((item) => Math.round(item.getWidth()))).toEqual([200, 100, 101]);
    expect(uploads).toEqual([]);
  });

  test('page selection errors are explained', async ({ page }) => {
    await page.goto('/tools/extract-pages');
    const panel = page.locator('#try-in-browser');
    await panel.locator('input[type=file]').setInputFiles({
      name: 'doc.pdf', mimeType: 'application/pdf', buffer: await samplePdf(3, 100),
    });
    await expect(panel.getByText(/3 pages|3 pagini/)).toBeVisible();
    await panel.getByLabel(/^pages|^pagini/i).fill('7');
    await panel.getByRole('button', { name: /process and download|procesează și descarcă/i }).click();
    await expect(panel.getByRole('alert')).toContainText(/1-3, 5, 8-z/);
  });
});
