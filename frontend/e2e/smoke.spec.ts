import { test, expect } from '@playwright/test';
import fs from 'node:fs';
import path from 'node:path';

const email = process.env.DOCFORGE_E2E_EMAIL;
const password = process.env.DOCFORGE_E2E_PASSWORD;

test.describe('DocForge public smoke', () => {
  test('landing page and tools render', async ({ page }) => {
    const errors: string[] = [];
    page.on('console', (message) => {
      if (message.type() === 'error') errors.push(message.text());
    });
    await page.goto('/');
    await expect(page.getByRole('heading', { level: 1 })).toContainText(
      /documents|documente/i,
    );
    await page.getByRole('link', { name: /explore tools|explorează instrumentele/i }).first().click();
    await expect(page.getByRole('heading', { level: 1 })).toContainText(
      /document tools|instrumente/i,
    );
    const relevant = errors.filter(
      (text) =>
        !text.includes('favicon') &&
        !text.includes('Executing inline script') &&
        !text.includes('status of 401') &&
        !text.includes('cloudflareinsights'),
    );
    expect(relevant).toEqual([]);
  });

  test('mobile landing layout has no horizontal overflow', async ({ page }) => {
    await page.setViewportSize({ width: 390, height: 844 });
    await page.goto('/');
    await expect(page.getByRole('heading', { level: 1 })).toBeVisible();
    const overflow = await page.evaluate(
      () => document.documentElement.scrollWidth - document.documentElement.clientWidth,
    );
    expect(overflow).toBeLessThanOrEqual(2);
  });
});

test.describe('DocForge authenticated workflow', () => {
  test.skip(!email || !password, 'DOCFORGE_E2E_EMAIL/PASSWORD not configured');

  test('login, upload, view, compress and clean up', async ({ page }) => {
    const request = page.context().request;
    await page.goto('/login');
    await page.locator('input[type="email"]').fill(email!);
    await page.locator('input[type="password"]').fill(password!);
    await page.getByRole('button', { name: /sign in|conectare/i }).click();
    await page.waitForURL(/\/app/);

    const me = await request.get('/api/v1/auth/me');
    expect(me.ok()).toBeTruthy();
    const session = await me.json();
    const csrf = session.csrf_token as string;
    expect(csrf.length).toBeGreaterThan(10);

    const filename = `smoke-${Date.now()}.pdf`;
    const fixture = path.join(process.cwd(), 'e2e', 'fixtures', 'sample.pdf');
    const temporary = path.join('/tmp', filename);
    fs.copyFileSync(fixture, temporary);

    const uploadResponse = await request.post('/api/v1/documents', {
      headers: { 'X-CSRF-Token': csrf },
      multipart: {
        file: {
          name: filename,
          mimeType: 'application/pdf',
          buffer: fs.readFileSync(temporary),
        },
      },
    });
    expect(uploadResponse.status()).toBe(201);
    const uploadBody = await uploadResponse.json();
    const documentId = uploadBody.documents[0].id as string;
    expect(documentId).toBeTruthy();

    let document: Record<string, unknown> | null = null;
    for (let attempt = 0; attempt < 40; attempt += 1) {
      const response = await request.get(`/api/v1/documents/${documentId}`);
      document = await response.json();
      if (document.status === 'ready') break;
      await page.waitForTimeout(500);
    }
    expect(document?.status).toBe('ready');
    expect(document?.page_count).toBe(4);

    await page.goto(`/app/documents/${documentId}`);
    await expect(page.locator('canvas').first()).toBeVisible();
    await expect(page.getByText(filename).first()).toBeVisible();

    const jobResponse = await request.post('/api/v1/jobs', {
      headers: { 'X-CSRF-Token': csrf },
      data: {
        kind: 'compress',
        document_ids: [documentId],
        params: { preset: 'balanced' },
      },
    });
    expect(jobResponse.status()).toBe(201);
    const jobId = (await jobResponse.json()).job.id as string;

    let job: Record<string, unknown> | null = null;
    for (let attempt = 0; attempt < 80; attempt += 1) {
      const response = await request.get(`/api/v1/jobs/${jobId}`);
      job = (await response.json()).job;
      if (job.status === 'succeeded' || job.status === 'failed') break;
      await page.waitForTimeout(500);
    }
    expect(job?.status).toBe('succeeded');
    const outputIds = (job?.output_ids as string[]) ?? [];
    expect(outputIds.length).toBe(1);

    const download = await request.get(`/api/v1/jobs/${jobId}/download`);
    expect(download.ok()).toBeTruthy();
    expect((await download.body()).length).toBeGreaterThan(1000);

    await request.delete(`/api/v1/documents/${documentId}`, {
      headers: { 'X-CSRF-Token': csrf },
    });
    for (const outputId of outputIds) {
      await request.delete(`/api/v1/documents/${outputId}`, {
        headers: { 'X-CSRF-Token': csrf },
      });
    }
    fs.unlinkSync(temporary);
  });
});
