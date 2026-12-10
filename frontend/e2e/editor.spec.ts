import { test, expect } from '@playwright/test';
import fs from 'node:fs';
import path from 'node:path';

const email = process.env.DOCFORGE_E2E_EMAIL;
const password = process.env.DOCFORGE_E2E_PASSWORD;

test.describe('DocForge editor', () => {
  test.skip(!email || !password, 'credentials not configured');

  test('adds text and exports a PDF', async ({ page }) => {
    const request = page.context().request;
    await page.goto('/login');
    await page.locator('input[type="email"]').fill(email!);
    await page.locator('input[type="password"]').fill(password!);
    await page.getByRole('button', { name: /sign in|conectare/i }).click();
    await page.waitForURL(/\/app/);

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

    for (let attempt = 0; attempt < 40; attempt += 1) {
      const doc = await (await request.get(`/api/v1/documents/${docId}`)).json();
      if (doc.status === 'ready') break;
      await page.waitForTimeout(500);
    }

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
});
