import { test, expect, type APIRequestContext } from '@playwright/test';
import fs from 'node:fs';
import path from 'node:path';

import { login } from './login';

const email = process.env.DOCFORGE_E2E_EMAIL;
const password = process.env.DOCFORGE_E2E_PASSWORD;

async function createOutputFolder(request: APIRequestContext, csrf: string, label: string) {
  const response = await request.post('/api/v1/folders', {
    headers: { 'X-CSRF-Token': csrf },
    data: { name: `${label} ${Date.now()}` },
  });
  expect(response.status()).toBe(201);
  return (await response.json()).id as string;
}

async function expectOutputsInFolder(request: APIRequestContext, ids: string[], folderId: string) {
  for (const id of ids) {
    const response = await request.get(`/api/v1/documents/${id}`);
    expect(response.ok()).toBeTruthy();
    expect((await response.json()).folder_id).toBe(folderId);
  }
}

test.describe('DocForge workflow studio', () => {
  test.skip(!email || !password, 'credentials not configured');

  test('a failing later workflow step keeps intermediate files out of the library', async ({ request, baseURL }) => {
    test.skip(!baseURL || new URL(baseURL).hostname !== '127.0.0.1', 'Uses an isolated workflow fixture');
    const me = await request.get('/api/v1/auth/me');
    expect(me.status()).toBe(200);
    const csrf = (await me.json()).csrf_token;
    const headers = { 'X-CSRF-Token': csrf };
    const source = fs.readFileSync(path.join(process.cwd(), 'e2e', 'fixtures', 'sample.pdf'));
    const uploaded = await request.post('/api/v1/documents', {
      headers,
      multipart: { file: { name: 'workflow-failure.pdf', mimeType: 'application/pdf', buffer: source } },
    });
    expect(uploaded.status()).toBe(201);
    const id = (await uploaded.json()).documents[0].id;
    const doc = `/api/v1/documents/${id}`;
    await expect.poll(async () => (await (await request.get(doc)).json()).status).toBe('ready');
    const folder = await createOutputFolder(request, csrf, 'Failed workflow fixture');
    const saved = await request.post('/api/v1/workflows', {
      headers, data: { name: 'Workflow runtime failure', steps: [
        { kind: 'merge', mode: 'combined', params: {} },
        { kind: 'extract_pages', mode: 'each', params: { pages: '9999' } },
      ] },
    });
    expect(saved.status()).toBe(201);
    const workflow = `/api/v1/workflows/${(await saved.json()).workflow.id}`;
    const submitted = await request.post(workflow + '/run', {
      headers, data: { document_ids: [id, id], folder_id: folder },
    });
    expect(submitted.status()).toBe(201);
    const job = `/api/v1/jobs/${(await submitted.json()).job.id}`;
    await expect.poll(async () => (await (await request.get(job)).json()).job.status).toBe('failed');
    const result = (await (await request.get(job)).json()).job;
    expect(result.error).toMatch(/page/i);
    expect(result.output_ids).toEqual([]);
    expect((await (await request.get(job + '/outputs')).json()).documents).toEqual([]);
    expect((await request.get(job + '/download')).status()).toBe(409);
    expect((await (await request.get(`/api/v1/documents?folder=${folder}`)).json()).documents).toEqual([]);
    expect((await (await request.get(doc + '/file')).body()).equals(source)).toBe(true);
  });

  test('creates and runs a saved workflow through the UI', async ({ page }) => {
    const request = page.context().request;
    await login(page);
    const me = await (await request.get('/api/v1/auth/me')).json();
    const csrf = me.csrf_token as string;
    const folderId = await createOutputFolder(request, csrf, 'Workflow output');
    const fixture = path.join(process.cwd(), 'e2e', 'fixtures', 'sample.pdf');
    const names: string[] = [];
    const ids: string[] = [];
    for (let index = 0; index < 2; index += 1) {
      const name = `wf-ui-${Date.now()}-${index}.pdf`;
      const upload = await request.post('/api/v1/documents', {
        headers: { 'X-CSRF-Token': csrf },
        multipart: {
          file: { name, mimeType: 'application/pdf', buffer: fs.readFileSync(fixture) },
        },
      });
      expect(upload.status()).toBe(201);
      ids.push((await upload.json()).documents[0].id as string);
      names.push(name);
    }
    for (const id of ids) {
      for (let attempt = 0; attempt < 40; attempt += 1) {
        const doc = await (await request.get(`/api/v1/documents/${id}`)).json();
        if (doc.status === 'ready') break;
        await page.waitForTimeout(300);
      }
    }

    await page.goto('/app/workflows');
    await expect(page.getByRole('heading', { name: /workflows|fluxuri/i }).first()).toBeVisible();
    await page.getByRole('button', { name: /new workflow|flux nou/i }).first().click();
    await expect(page.getByRole('heading', { name: /workflow editor|editor de fluxuri/i })).toBeVisible();

    const nameInput = page.locator('input').first();
    await nameInput.fill(`UI workflow ${Date.now()}`);
    await page.getByRole('button', { name: /^Save$|^Salvează$/ }).click();
    await expect(page.getByText(/workflow saved|flux salvat/i)).toBeVisible();

    for (const name of names) {
      await page.getByText(name, { exact: true }).click();
    }
    await page.getByLabel(/save results to folder|salvează rezultatele în folder/i).selectOption(folderId);
    await page.getByRole('button', { name: /start workflow|pornește fluxul/i }).click();
    await page.waitForURL(/\/app\/jobs\//);
    const jobId = page.url().split('/').pop()!;
    let job: Record<string, unknown> | null = null;
    for (let attempt = 0; attempt < 80; attempt += 1) {
      job = (await (await request.get(`/api/v1/jobs/${jobId}`)).json()).job;
      if (job.status === 'succeeded' || job.status === 'failed') break;
      await page.waitForTimeout(500);
    }
    expect(job?.status).toBe('succeeded');
    const result = job?.result as Record<string, unknown>;
    expect(Array.isArray(result.steps)).toBeTruthy();
    expect((job?.output_ids as string[]).length).toBe(2);
    await expectOutputsInFolder(request, job?.output_ids as string[], folderId);
    await expect(page.getByText(/workflow steps|pașii fluxului/i)).toBeVisible({
      timeout: 30_000,
    });
  });

  test('runs an independent batch through the UI', async ({ page }) => {
    const request = page.context().request;
    await login(page);
    const me = await (await request.get('/api/v1/auth/me')).json();
    const folderId = await createOutputFolder(request, me.csrf_token, 'Batch output');
    await page.goto('/app/batch');
    await expect(page.getByRole('heading', { name: /batch processing|procesare în lot/i })).toBeVisible();

    const docs = await (await request.get('/api/v1/documents?limit=100')).json();
    const ready = (docs.documents as Array<{ name: string; status: string }>)
      .filter((doc) => doc.status === 'ready')
      .slice(0, 2);
    expect(ready.length).toBeGreaterThan(0);
    for (const doc of ready) {
      await page.getByText(doc.name, { exact: true }).first().click();
    }
    await page.getByLabel(/save results to folder|salvează rezultatele în folder/i).selectOption(folderId);
    await page.getByRole('button', { name: /start batch|pornește lotul/i }).click();
    await page.waitForURL(/\/app\/jobs\//);
    const jobId = page.url().split('/').pop()!;
    let job: Record<string, unknown> | null = null;
    for (let attempt = 0; attempt < 80; attempt += 1) {
      job = (await (await request.get(`/api/v1/jobs/${jobId}`)).json()).job;
      if (job.status === 'succeeded' || job.status === 'failed') break;
      await page.waitForTimeout(500);
    }
    expect(job?.status).toBe('succeeded');
    expect(((job?.output_ids as string[]) ?? []).length).toBeGreaterThan(0);
    await expectOutputsInFolder(request, job?.output_ids as string[], folderId);
    await expect(page.getByText(/batch results|rezultate lot/i)).toBeVisible({
      timeout: 30_000,
    });
  });
});
