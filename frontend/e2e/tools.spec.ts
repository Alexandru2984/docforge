import { test, expect } from '@playwright/test';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

import { login } from './login';

const email = process.env.DOCFORGE_E2E_EMAIL;
const password = process.env.DOCFORGE_E2E_PASSWORD;

test('compresses mixed pages while preserving text, page geometry and image colors', async ({
  request, baseURL,
}) => {
  test.skip(!email || !baseURL || new URL(baseURL).hostname !== '127.0.0.1',
    'Requires an isolated application with synthetic fixtures');
  const headers = { 'X-CSRF-Token': (await (await request.get('/api/v1/auth/me')).json()).csrf_token };
  const input = execFileSync('/usr/bin/python3', ['-c', `
import io, random, sys
from PIL import Image, ImageDraw
from reportlab.lib.utils import ImageReader
from reportlab.pdfgen import canvas
data = io.BytesIO()
c = canvas.Canvas(data, pagesize=(320, 240))
c.drawString(25, 210, 'Compression control text')
c.setStrokeColorRGB(0, .35, .2)
c.line(25, 190, 265, 190)
size = (520, 380)
image = Image.frombytes('RGB', size, random.Random(12).randbytes(3 * size[0] * size[1]))
ImageDraw.Draw(image).rectangle((130, 95, 390, 285), fill=(40, 100, 220))
c.drawImage(ImageReader(image), 40, 30, width=220, height=150)
c.showPage()
c.setPageSize((200, 300))
scan = Image.new('RGB', (350, 520), 'white')
ImageDraw.Draw(scan).rectangle((90, 150, 280, 380), fill=(40, 100, 220))
c.drawImage(ImageReader(scan), 0, 0, width=200, height=300)
c.save()
sys.stdout.buffer.write(data.getvalue())
`]);
  const uploadResponse = await request.post('/api/v1/documents', {
    headers,
    multipart: { file: { name: 'compression-matrix.pdf', mimeType: 'application/pdf', buffer: input } },
  });
  expect(uploadResponse.status()).toBe(201);
  const id = (await uploadResponse.json()).documents[0].id;
  const doc = `/api/v1/documents/${id}`;
  await expect.poll(async () => (await (await request.get(doc)).json()).status).toBe('ready');
  const text = (input: Buffer) => execFileSync('pdftotext', ['-layout', '-', '-'], { input, encoding: 'utf8' });
  for (const [target, met] of [[225_000, true], [512, false]] as const) {
    const submitted = await request.post('/api/v1/jobs', {
      headers, data: { kind: 'compress', document_ids: [id], params: { target_bytes: target, preset: 'balanced' } },
    });
    expect(submitted.status()).toBe(201);
    const job = `/api/v1/jobs/${(await submitted.json()).job.id}`;
    await expect.poll(async () => (await (await request.get(job)).json()).job.status).toBe('succeeded');
    const result = (await (await request.get(job)).json()).job.result;
    const download = await request.get(job + '/download');
    const output = await download.body();
    expect(download.status()).toBe(200);
    expect(result.output_size).toBe(output.length);
    expect(result.files[0].target_bytes).toBe(target);
    expect(result.target_met).toBe(output.length <= target);
    expect(result.target_met).toBe(met);
    expect(text(output)).toBe(text(input));
    execFileSync('/usr/bin/python3', ['-c', `
from pathlib import Path
import subprocess, sys, tempfile
import pikepdf
from PIL import Image
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    path = root / 'compressed.pdf'
    path.write_bytes(sys.stdin.buffer.read())
    with pikepdf.open(path) as pdf:
        assert [list(page.mediabox) for page in pdf.pages] == [[0, 0, 320, 240], [0, 0, 200, 300]]
        assert all(page.images for page in pdf.pages)
    subprocess.run(['pdftoppm', '-r', '72', '-png', str(path), str(root / 'page')],
                   check=True, capture_output=True, timeout=15)
    for i, point in enumerate(((150, 130), (100, 150)), 1):
        with Image.open(root / f'page-{i}.png') as page:
            color = page.getpixel(point)
            assert all(abs(actual - expected) < 35 for actual, expected in zip(color, (40, 100, 220))), color
`], { input: output });
  }
  expect((await (await request.get(doc + '/file')).body()).equals(input)).toBe(true);
});

test('repairs a PDF that failed analysis and preserves the source and page text', async ({
  request, baseURL,
}) => {
  test.skip(!email || !baseURL || new URL(baseURL).hostname !== '127.0.0.1',
    'Requires an isolated application with synthetic fixtures');
  const me = await request.get('/api/v1/auth/me');
  expect(me.status()).toBe(200);
  const headers = { 'X-CSRF-Token': (await me.json()).csrf_token };
  const sample = fs.readFileSync(path.join(process.cwd(), 'e2e', 'fixtures', 'sample.pdf'));
  const damaged = Buffer.from(sample.toString('latin1').replace(/startxref\s+\d+\s+%%EOF/, 'startxref\n0\n%%EOF'), 'latin1');
  expect(damaged.equals(sample)).toBe(false);
  const uploadResponse = await request.post('/api/v1/documents', {
    headers,
    multipart: { file: { name: 'repair-fixture.pdf', mimeType: 'application/pdf', buffer: damaged } },
  });
  expect(uploadResponse.status()).toBe(201);
  const id = (await uploadResponse.json()).documents[0].id;
  const doc = `/api/v1/documents/${id}`;
  await expect.poll(async () => (await (await request.get(doc)).json()).status).toBe('error');
  const data = { kind: 'repair_pdf', document_ids: [id] };
  const unconfirmed = await request.post('/api/v1/jobs', { headers, data });
  expect(unconfirmed.status()).toBe(409);
  expect((await unconfirmed.json()).error.code).toBe('signature_confirmation_required');
  const submitted = await request.post('/api/v1/jobs', {
    headers, data: { ...data, confirm_signatures: true },
  });
  expect(submitted.status()).toBe(201);
  const job = `/api/v1/jobs/${(await submitted.json()).job.id}`;
  await expect.poll(async () => (await (await request.get(job)).json()).job.status).toBe('succeeded');
  const download = await request.get(job + '/download');
  expect(download.status()).toBe(200);
  const body = await download.body();
  const text = (input: Buffer) => execFileSync('pdftotext', ['-', '-'], { input, encoding: 'utf8' });
  expect(text(body)).toBe(text(sample));
  expect((await (await request.get(doc + '/file')).body()).equals(damaged)).toBe(true);
});

async function upload(
  request: import('@playwright/test').APIRequestContext,
  csrf: string,
  fixture: string,
  name: string,
) {
  const response = await request.post('/api/v1/documents', {
    headers: { 'X-CSRF-Token': csrf },
    multipart: {
      file: {
        name,
        mimeType: 'application/pdf',
        buffer: fs.readFileSync(path.join(process.cwd(), 'e2e', 'fixtures', fixture)),
      },
    },
  });
  expect(response.status()).toBe(201);
  return (await response.json()).documents[0].id as string;
}

async function waitReady(
  page: import('@playwright/test').Page,
  request: import('@playwright/test').APIRequestContext,
  id: string,
) {
  for (let attempt = 0; attempt < 40; attempt += 1) {
    const doc = await (await request.get(`/api/v1/documents/${id}`)).json();
    if (doc.status === 'ready') return;
    await page.waitForTimeout(500);
  }
  throw new Error('document was not ready');
}

async function waitJob(
  page: import('@playwright/test').Page,
  request: import('@playwright/test').APIRequestContext,
  jobId: string,
) {
  let job: Record<string, unknown> = {};
  for (let attempt = 0; attempt < 100; attempt += 1) {
    job = (await (await request.get(`/api/v1/jobs/${jobId}`)).json()).job;
    if (job.status === 'succeeded' || job.status === 'failed') return job;
    await page.waitForTimeout(500);
  }
  return job;
}

test.describe('DocForge tool workflows', () => {
  test.skip(!email || !password, 'credentials not configured');

  test('compress through the tool UI', async ({ page }) => {
    const request = page.context().request;
    await login(page);
    const me = await (await request.get('/api/v1/auth/me')).json();
    const csrf = me.csrf_token as string;
    const docId = await upload(request, csrf, 'sample.pdf', `tool-${Date.now()}.pdf`);
    await waitReady(page, request, docId);

    await page.goto(`/app/tools/compress?doc=${docId}`);
    await page.getByRole('button', { name: /Run tool|Rulează instrumentul/i }).click();
    await page.waitForURL(/\/app\/jobs\/[0-9a-f-]+/);
    const jobId = page.url().split('/').pop()!;
    const job = await waitJob(page, request, jobId);
    expect(job.status).toBe('succeeded');
    const outputs = (job.output_ids as string[]) ?? [];
    expect(outputs.length).toBe(1);
    for (const id of [docId, ...outputs]) {
      await request.delete(`/api/v1/documents/${id}`, {
        headers: { 'X-CSRF-Token': csrf },
      });
    }
  });

  test('redact through the tool UI and verify text removal', async ({ page }) => {
    const request = page.context().request;
    await login(page);
    const me = await (await request.get('/api/v1/auth/me')).json();
    const csrf = me.csrf_token as string;
    const docId = await upload(request, csrf, 'redact.pdf', `redact-${Date.now()}.pdf`);
    await waitReady(page, request, docId);

    await page.goto(`/app/tools/redact?doc=${docId}`);
    const overlay = page.locator('.cursor-crosshair').first();
    await expect(overlay).toBeVisible();
    const box = await overlay.boundingBox();
    expect(box).not.toBeNull();
    await page.mouse.move(box!.x + box!.width * 0.08, box!.y + box!.height * 0.12);
    await page.mouse.down();
    await page.mouse.move(box!.x + box!.width * 0.85, box!.y + box!.height * 0.18, { steps: 8 });
    await page.mouse.up();
    await page.getByPlaceholder('SECRET, classified').fill('SECRET-REDACT');
    await page.getByRole('button', { name: /Run tool|Rulează instrumentul/i }).click();
    await page.waitForURL(/\/app\/jobs\/[0-9a-f-]+/);
    const jobId = page.url().split('/').pop()!;
    const job = await waitJob(page, request, jobId);
    expect(job.status).toBe('succeeded');
    const result = job.result as Record<string, unknown>;
    const verification = result.verification as { terms_found: string[]; text_checked: boolean };
    expect(verification.text_checked).toBe(true);
    expect(verification.terms_found).toEqual([]);
    const outputs = (job.output_ids as string[]) ?? [];
    for (const id of [docId, ...outputs]) {
      await request.delete(`/api/v1/documents/${id}`, {
        headers: { 'X-CSRF-Token': csrf },
      });
    }
  });
});

test.describe('DocForge advanced imposition', () => {
  test.skip(!email || !password, 'credentials not configured');

  test('N-up through the tool UI', async ({ page }) => {
    const request = page.context().request;
    await login(page);
    const me = await (await request.get('/api/v1/auth/me')).json();
    const csrf = me.csrf_token as string;
    const docId = await upload(request, csrf, 'sample.pdf', `nup-${Date.now()}.pdf`);
    await waitReady(page, request, docId);

    await page.goto(`/app/tools/nup?doc=${docId}`);
    await page.getByRole('button', { name: /Run tool|Rulează instrumentul/i }).click();
    await page.waitForURL(/\/app\/jobs\/[0-9a-f-]+/);
    const jobId = page.url().split('/').pop()!;
    const job = await waitJob(page, request, jobId);
    expect(job.status).toBe('succeeded');
    const result = job.result as Record<string, unknown>;
    expect(result.output_pages).toBe(1);
    const outputs = (job.output_ids as string[]) ?? [];
    expect(outputs.length).toBe(1);
    const download = await request.get(`/api/v1/jobs/${jobId}/download`);
    expect(download.ok()).toBeTruthy();
    for (const id of [docId, ...outputs]) {
      await request.delete(`/api/v1/documents/${id}`, {
        headers: { 'X-CSRF-Token': csrf },
      });
    }
  });
});
