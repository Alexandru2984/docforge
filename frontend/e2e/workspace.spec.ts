import { test, expect } from '@playwright/test';
import fs from 'node:fs';
import path from 'node:path';

const email = process.env.DOCFORGE_E2E_EMAIL;
const password = process.env.DOCFORGE_E2E_PASSWORD;

async function login(page: import('@playwright/test').Page) {
  await page.goto('/login');
  await page.locator('input[type="email"]').fill(email!);
  await page.locator('input[type="password"]').fill(password!);
  await page.getByRole('button', { name: /sign in|conectare/i }).click();
  await page.waitForURL(/\/app/);
}

test.describe('DocForge workspace persistence', () => {
  test.skip(!email || !password, 'credentials not configured');

  test('editor draft autosave, recovery and trash restore', async ({ page }) => {
    const request = page.context().request;
    await login(page);
    const me = await (await request.get('/api/v1/auth/me')).json();
    const csrf = me.csrf_token as string;
    const fixture = path.join(process.cwd(), 'e2e', 'fixtures', 'sample.pdf');
    const name = `workspace-${Date.now()}.pdf`;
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
    const box = await page.getByRole('application').boundingBox();
    expect(box).not.toBeNull();
    await page.mouse.click(box!.x + box!.width * 0.3, box!.y + box!.height * 0.3);
    await page.locator('textarea').first().fill(`Workspace draft ${Date.now()}`);
    await page.waitForTimeout(2500);

    const draftsResponse = await request.get('/api/v1/drafts');
    const drafts = (await draftsResponse.json()).drafts as Array<{
      id: string;
      document_id: string;
      name: string;
    }>;
    const draft = drafts.find((item) => item.document_id === docId);
    expect(draft).toBeTruthy();

    await page.goto(`/app/documents/${docId}/edit?draft=${draft!.id}`);
    await page.waitForTimeout(2200);
    await expect(page.getByText(/Workspace draft/).first()).toBeVisible();

    await page.goto('/app/drafts');
    await expect(page.getByText(draft!.name).first()).toBeVisible();

    await request.delete(`/api/v1/documents/${docId}`, {
      headers: { 'X-CSRF-Token': csrf },
    });
    await page.goto('/app/trash');
    await expect(page.getByText(name).first()).toBeVisible();
    await request.post(`/api/v1/documents/${docId}/restore`, {
      headers: { 'X-CSRF-Token': csrf },
    });
    await request.delete(`/api/v1/documents/${docId}`, {
      headers: { 'X-CSRF-Token': csrf },
    });
    await request.delete(`/api/v1/documents/${docId}/permanent`, {
      headers: { 'X-CSRF-Token': csrf },
    });
  });
});
