import { test, expect } from '@playwright/test';
import fs from 'node:fs';
import path from 'node:path';

import { login } from './login';

const email = process.env.DOCFORGE_E2E_EMAIL;
const password = process.env.DOCFORGE_E2E_PASSWORD;

test.describe('DocForge productivity', () => {
  test.skip(!email || !password, 'credentials not configured');

  test('command palette opens tools and sections', async ({ page }) => {
    await login(page);
    await page.goto('/app');
    await page.getByRole('button', { name: /command palette|paleta de comenzi/i }).click();
    const input = page.getByPlaceholder(/search tools|unelte|sections|secțiuni/i);
    await expect(input).toBeVisible();
    await input.fill('Workflows');
    await page.keyboard.press('Enter');
    await expect(page).toHaveURL(/\/app\/workflows/);
  });

  test('bookmark editor writes a validated outline', async ({ page }) => {
    const request = page.context().request;
    await login(page);
    const me = await (await request.get('/api/v1/auth/me')).json();
    const csrf = me.csrf_token as string;
    const fixture = path.join(process.cwd(), 'e2e', 'fixtures', 'sample.pdf');
    const name = `bookmarks-${Date.now()}.pdf`;
    const upload = await request.post('/api/v1/documents', {
      headers: { 'X-CSRF-Token': csrf },
      multipart: {
        file: { name, mimeType: 'application/pdf', buffer: fs.readFileSync(fixture) },
      },
    });
    expect(upload.status()).toBe(201);
    const id = (await upload.json()).documents[0].id as string;
    for (let attempt = 0; attempt < 40; attempt += 1) {
      const doc = await (await request.get(`/api/v1/documents/${id}`)).json();
      if (doc.status === 'ready') break;
      await page.waitForTimeout(300);
    }

    await page.goto(`/app/documents/${id}/bookmarks`);
    await expect(
      page.getByRole('heading', { level: 1, name: /bookmarks|semne de carte/i }),
    ).toBeVisible();
    await page.getByRole('button', { name: /add bookmark|adaugă semn/i }).first().click();
    await page.getByLabel(/bookmark title|titlu semn/i).fill('Introduction');
    await page.getByRole('button', { name: /^Save$|^Salvează$/ }).click();
    await page.waitForURL(/\/app\/jobs\//);
    const jobId = page.url().split('/').pop()!;
    let job: Record<string, unknown> | null = null;
    for (let attempt = 0; attempt < 80; attempt += 1) {
      job = (await (await request.get(`/api/v1/jobs/${jobId}`)).json()).job;
      if (job.status === 'succeeded' || job.status === 'failed') break;
      await page.waitForTimeout(400);
    }
    expect(job?.status).toBe('succeeded');
    const result = job?.result as Record<string, unknown>;
    expect(result.nodes).toBe(1);
    const output = (job?.output_ids as string[])[0];

    for (const documentId of [output, id]) {
      await request.delete(`/api/v1/documents/${documentId}`, {
        headers: { 'X-CSRF-Token': csrf },
      });
      await request.delete(`/api/v1/documents/${documentId}/permanent`, {
        headers: { 'X-CSRF-Token': csrf },
      });
    }
  });
});
