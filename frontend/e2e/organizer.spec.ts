import { test, expect } from '@playwright/test';
import fs from 'node:fs';
import path from 'node:path';

import { login } from './login';

const email = process.env.DOCFORGE_E2E_EMAIL;
const password = process.env.DOCFORGE_E2E_PASSWORD;

test.describe('DocForge public SEO', () => {
  test.use({ storageState: { cookies: [], origins: [] } });

  test('tool landing pages expose indexable metadata', async ({ page }) => {
    await page.goto('/tools/merge-pdf');
    await expect(page.getByRole('heading', { level: 1 })).toContainText(
      /merge pdf files online/i,
    );
    await expect(page).toHaveTitle(/Merge PDF files online — DocForge/);

    const canonical = await page
      .locator('link[rel="canonical"]')
      .getAttribute('href');
    expect(canonical).toBe('https://docforge.micutu.com/tools/merge-pdf');

    const robots = await page
      .locator('meta[name="robots"]')
      .getAttribute('content');
    expect(robots).toContain('index');

    const jsonLd = await page
      .locator('script[type="application/ld+json"]')
      .count();
    expect(jsonLd).toBeGreaterThan(0);
    await expect(
      page.getByRole('link', { name: /sign in to use this tool/i }).first(),
    ).toBeVisible();
  });

  test('unknown tool slugs are not indexable', async ({ page }) => {
    await page.goto('/tools/not-a-real-tool');
    await expect(page.locator('meta[name="robots"]')).toHaveAttribute(
      'content',
      /noindex/,
    );
  });
});

test.describe('DocForge page organizer', () => {
  test.skip(!email || !password, 'credentials not configured');

  test('organizes pages in one job and lists the output as a version', async ({
    page,
  }) => {
    const request = page.context().request;
    await login(page);

    const me = await (await request.get('/api/v1/auth/me')).json();
    const csrf = me.csrf_token as string;
    const name = `organize-${Date.now()}.pdf`;
    const fixture = path.join(process.cwd(), 'e2e', 'fixtures', 'sample.pdf');
    const upload = await request.post('/api/v1/documents', {
      headers: { 'X-CSRF-Token': csrf },
      multipart: {
        file: {
          name,
          mimeType: 'application/pdf',
          buffer: fs.readFileSync(fixture),
        },
      },
    });
    expect(upload.status()).toBe(201);
    const sourceId = (await upload.json()).documents[0].id as string;
    for (let attempt = 0; attempt < 40; attempt += 1) {
      const doc = await (
        await request.get(`/api/v1/documents/${sourceId}`)
      ).json();
      if (doc.status === 'ready') break;
      await page.waitForTimeout(500);
    }

    await page.goto(`/app/organize/${sourceId}`);
    await expect(
      page.getByRole('heading', { name: /organize pages|organizează paginile/i }),
    ).toBeVisible();
    await expect(page.getByRole('button', { name: /duplicate page/i }).first()).toBeVisible();

    await page.getByRole('button', { name: /duplicate page/i }).first().click();
    await page.getByRole('button', { name: /rotate 90 degrees/i }).first().click();
    await page.getByRole('button', { name: /remove page/i }).last().click();
    await page.getByRole('button', { name: /add blank page/i }).first().click();
    await page.getByRole('button', { name: /create pdf|creează pdf/i }).first().click();

    await page.waitForURL(/\/app\/jobs\//);
    const jobId = page.url().split('/').pop()!;
    let job: Record<string, unknown> | null = null;
    for (let attempt = 0; attempt < 80; attempt += 1) {
      job = (await (await request.get(`/api/v1/jobs/${jobId}`)).json()).job;
      if (job.status === 'succeeded' || job.status === 'failed') break;
      await page.waitForTimeout(500);
    }
    expect(job?.status).toBe('succeeded');
    const outputs = (job?.output_ids as string[]) ?? [];
    expect(outputs.length).toBe(1);

    const output = await (
      await request.get(`/api/v1/documents/${outputs[0]}`)
    ).json();
    expect(output.page_count).toBe(5);

    await page.goto(`/app/documents/${sourceId}`);
    await expect(page.getByText(/2 versions|2 versiuni/i)).toBeVisible();

    for (const id of [outputs[0], sourceId]) {
      await request.delete(`/api/v1/documents/${id}`, {
        headers: { 'X-CSRF-Token': csrf },
      });
      await request.delete(`/api/v1/documents/${id}/permanent`, {
        headers: { 'X-CSRF-Token': csrf },
      });
    }
  });
});
