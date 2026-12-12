import { execFileSync } from 'node:child_process';
import { test, expect, type APIRequestContext } from '@playwright/test';
import fs from 'node:fs';
import path from 'node:path';

import { login } from './login';

const email = process.env.DOCFORGE_E2E_EMAIL;
const password = process.env.DOCFORGE_E2E_PASSWORD;

async function waitUntilReady(request: APIRequestContext, docId: string) {
  await expect
    .poll(
      async () => {
        const doc = await (await request.get(`/api/v1/documents/${docId}`)).json();
        return doc.status as string;
      },
      { timeout: 30_000 },
    )
    .toBe('ready');
}

test.describe('DocForge editor', () => {
  test.skip(!email || !password, 'credentials not configured');

  test('adds text and exports a PDF', async ({ page }) => {
    const request = page.context().request;
    await login(page);

    const me = await (await request.get('/api/v1/auth/me')).json();
    const csrf = me.csrf_token as string;
    const fixture = path.join(process.cwd(), 'e2e', 'fixtures', 'sample.pdf');
    const name = `editor-${Date.now()}.pdf`;
    const upload = await request.post('/api/v1/documents', {
      headers: { 'X-CSRF-Token': csrf },
      multipart: {
        file: { name, mimeType: 'application/pdf', buffer: fs.readFileSync(fixture) },
      },
    });
    expect(upload.status()).toBe(201);
    const docId = (await upload.json()).documents[0].id as string;

    await waitUntilReady(request, docId);

    await page.goto(`/app/documents/${docId}/edit`);
    await expect(page.getByRole('application')).toBeVisible();
    await page.getByRole('button', { name: /^Text$/ }).click();
    const canvasBox = await page.getByRole('application').boundingBox();
    expect(canvasBox).not.toBeNull();
    await page.mouse.click(
      canvasBox!.x + canvasBox!.width * 0.25,
      canvasBox!.y + canvasBox!.height * 0.3,
    );
    const textarea = page.locator('textarea').first();
    await expect(textarea).toBeVisible();
    await textarea.fill('E2E overlay text 2026');
    await page.getByRole('button', { name: /Export PDF|Exportă PDF/i }).click();
    await page.waitForURL(/\/app\/jobs\/[0-9a-f-]+/);
    const jobId = page.url().split('/').pop()!;
    let job: Record<string, unknown> = {};
    for (let attempt = 0; attempt < 80; attempt += 1) {
      job = (await (await request.get(`/api/v1/jobs/${jobId}`)).json()).job;
      if (job.status === 'succeeded' || job.status === 'failed') break;
      await page.waitForTimeout(500);
    }
    expect(job.status).toBe('succeeded');
    const outputIds = (job.output_ids as string[]) ?? [];
    expect(outputIds.length).toBe(1);
    const download = await request.get(`/api/v1/jobs/${jobId}/download`);
    expect(download.ok()).toBeTruthy();
    expect((await download.body()).length).toBeGreaterThan(1000);

    await request.delete(`/api/v1/jobs/${jobId}`, {
      headers: { 'X-CSRF-Token': csrf },
    }).catch(() => undefined);
    for (const id of [docId, ...outputIds]) {
      await request.delete(`/api/v1/documents/${id}`, {
        headers: { 'X-CSRF-Token': csrf },
      });
    }
  });

  test('groups, aligns, locks and persists multiple objects', async ({ page }) => {
    const request = page.context().request;
    await login(page);
    const me = await (await request.get('/api/v1/auth/me')).json();
    const csrf = me.csrf_token as string;
    const fixture = path.join(process.cwd(), 'e2e', 'fixtures', 'sample.pdf');
    const name = `group-${Date.now()}.pdf`;
    const upload = await request.post('/api/v1/documents', {
      headers: { 'X-CSRF-Token': csrf },
      multipart: {
        file: { name, mimeType: 'application/pdf', buffer: fs.readFileSync(fixture) },
      },
    });
    const docId = (await upload.json()).documents[0].id as string;
    await waitUntilReady(request, docId);
    await page.goto(`/app/documents/${docId}/edit`);
    const canvas = page.getByRole('application');
    await expect(canvas).toBeVisible();
    const box = await canvas.boundingBox();
    expect(box).not.toBeNull();
    for (const [x, y] of [[0.2, 0.25], [0.45, 0.45]]) {
      await page.getByRole('button', { name: /^Text$/ }).click();
      await page.mouse.click(box!.x + box!.width * x, box!.y + box!.height * y);
      await page.locator('textarea').first().fill(`Grouped ${x}`);
    }
    const objects = page.locator('[data-object-id]');
    await expect(objects).toHaveCount(2);
    await objects.nth(0).click();
    await page.keyboard.down('Control');
    await objects.nth(1).click();
    await page.keyboard.up('Control');
    await page.getByRole('button', { name: /^Group$/ }).first().click();
    await page.getByRole('button', { name: /align left/i }).first().click();
    await page.getByRole('button', { name: /^Lock$/ }).click();
    await page.waitForTimeout(2600);
    const drafts = await (await request.get(`/api/v1/documents/${docId}/drafts`)).json();
    const draft = (drafts.drafts as Array<{ id: string }>)[0];
    expect(draft).toBeTruthy();
    const payload = await (await request.get(`/api/v1/drafts/${draft.id}`)).json();
    const pageObjects = payload.draft.payload.pages['1'] as Array<Record<string, unknown>>;
    expect(pageObjects).toHaveLength(2);
    expect(pageObjects[0].groupId).toBe(pageObjects[1].groupId);
    expect(pageObjects[0].groupId).toBeTruthy();
    expect(pageObjects[0].x).toBe(pageObjects[1].x);
    expect(pageObjects[0].locked).toBe(true);
    await request.delete(`/api/v1/documents/${docId}`, {
      headers: { 'X-CSRF-Token': csrf },
    });
    await request.delete(`/api/v1/documents/${docId}/permanent`, {
      headers: { 'X-CSRF-Token': csrf },
    });
  });

  test('preserves highlight geometry across zoom and viewport changes', async ({ page, baseURL }) => {
    test.skip(!baseURL || new URL(baseURL).hostname !== '127.0.0.1', 'Uses an isolated PDF fixture');
    const request = page.context().request;
    await login(page);
    const session = await (await request.get('/api/v1/auth/me')).json();
    const headers = { 'X-CSRF-Token': session.csrf_token };
    const input = execFileSync('/usr/bin/python3', ['-c', `
import io, sys, pikepdf
with pikepdf.Pdf.new() as pdf:
    first = pdf.add_blank_page(page_size=(360, 250))
    first.MediaBox = pikepdf.Array([10, 20, 370, 270])
    first.CropBox = pikepdf.Array([40, 35, 310, 205])
    first.Rotate = 90
    pdf.add_blank_page(page_size=(180, 310))
    data = io.BytesIO()
    pdf.save(data)
    sys.stdout.buffer.write(data.getvalue())
`]);
    const upload = await request.post('/api/v1/documents', {
      headers,
      multipart: { file: { name: 'editor-geometry.pdf', mimeType: 'application/pdf', buffer: input } },
    });
    expect(upload.status()).toBe(201);
    const docId = (await upload.json()).documents[0].id;
    await waitUntilReady(request, docId);
    await page.goto(`/app/documents/${docId}/edit`);
    const canvas = page.getByRole('application');
    const ratio = async () => {
      const box = await canvas.boundingBox();
      return box ? box.width / box.height : 0;
    };
    const bounds = async () => {
      const sheet = await canvas.boundingBox();
      const mark = await page.locator('[data-object-id]').boundingBox();
      if (!sheet || !mark) return [];
      return [
        (mark.x - sheet.x) / sheet.width, (mark.y - sheet.y) / sheet.height,
        mark.width / sheet.width, mark.height / sheet.height,
      ];
    };
    const highlight = async (x: number, y: number) => {
      await page.getByRole('button', { name: /^Highlight$|Evidențiere/ }).click();
      await canvas.scrollIntoViewIfNeeded();
      const box = await canvas.boundingBox();
      expect(box).toBeTruthy();
      const left = box!.x + x * box!.width;
      const top = box!.y + y * box!.height;
      await page.mouse.move(left, top);
      await page.mouse.down();
      await page.mouse.move(left + box!.width * 0.18, top + box!.height * 0.14, { steps: 4 });
      await page.mouse.up();
      await expect(page.locator('[data-object-id]')).toHaveCount(1);
      const expected = [x, y, 0.18, 0.14];
      await expect.poll(async () => (await bounds()).map((value) => Math.round(value * 100)))
        .toEqual(expected.map((value) => Math.round(value * 100)));
      return expected;
    };
    await expect.poll(ratio).toBeCloseTo(170 / 270, 2);
    await page.getByRole('button', { name: /Zoom out|Micșorează/ }).click();
    await highlight(0.2, 0.15);
    await page.getByRole('button', { name: /Zoom in|Mărește/ }).click();
    await expect.poll(async () => (await bounds()).map((value) => Math.round(value * 100)))
      .toEqual([20, 15, 18, 14]);
    await page.setViewportSize({ width: 390, height: 844 });
    await page.getByRole('button', { name: /Fit width|Potrivește lățimea/ }).click();
    await expect.poll(async () => (await bounds()).map((value) => Math.round(value * 100)))
      .toEqual([20, 15, 18, 14]);
    await page.setViewportSize({ width: 1440, height: 960 });
    await page.getByRole('button', { name: 'Page 2', exact: true }).click();
    await expect.poll(ratio).toBeCloseTo(180 / 310, 2);
    await page.getByRole('button', { name: /Zoom out|Micșorează/ }).click();
    await highlight(0.53, 0.23);
    await page.getByRole('button', { name: /Export PDF|Exportă PDF/i }).click();
    await page.waitForURL(/\/app\/jobs\/[0-9a-f-]+/);
    const job = `/api/v1/jobs/${page.url().split('/').pop()}`;
    await expect.poll(async () => (await (await request.get(job)).json()).job.status)
      .toBe('succeeded');
    const download = await request.get(job + '/download');
    expect(download.status()).toBe(200);
    execFileSync('/usr/bin/python3', ['-c', `
from pathlib import Path
import subprocess, sys, tempfile
from PIL import Image
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    exported = root / 'output.pdf'
    exported.write_bytes(sys.stdin.buffer.read())
    subprocess.run(['pdftoppm', '-r', '72', '-png', '-cropbox', str(exported), str(root / 'page')],
                   check=True, capture_output=True, timeout=15)
    for number, (width, height, x, y) in enumerate(((170, 270, .2, .15), (180, 310, .53, .23)), 1):
        with Image.open(root / f'page-{number}.png') as page:
            assert page.size == (width, height), page.size
            rgb = page.getpixel((int(width * (x + .09)), int(height * (y + .07))))
            assert rgb[0] > 245 and rgb[2] < 235, rgb
            assert page.getpixel((int(width * (x - .04)), int(height * (y + .07)))) == (255, 255, 255)
            assert page.getpixel((int(width * (x + .22)), int(height * (y + .07)))) == (255, 255, 255)
`], { input: await download.body() });
    expect((await (await request.get(`/api/v1/documents/${docId}/file`)).body()).equals(input)).toBe(true);
  });
});
