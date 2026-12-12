import { readFile } from 'node:fs/promises';
import { test, expect } from '@playwright/test';
import AxeBuilder from '@axe-core/playwright';

import { login } from './login';

test.describe('DocForge accessibility smoke', () => {
  test('public pages have no serious automated violations', async ({ page }) => {
    for (const path of ['/', '/ro', '/tools', '/tools/merge-pdf', '/ro/tools/merge-pdf', '/ro/help', '/ro/privacy', '/login']) {
      await page.goto(path);
      await expect(page.locator('#root h1')).toBeVisible();
      const results = await new AxeBuilder({ page })
        .withTags(['wcag2a', 'wcag2aa'])
        .analyze();
      const serious = results.violations.filter((item) =>
        ['serious', 'critical'].includes(item.impact ?? ''),
      );
      expect(
        serious.flatMap((item) => item.nodes.map((node) =>
          `${path}: ${item.id} ${node.target.join(' ')}`)),
      ).toEqual([]);
    }
  });

  test('authenticated workspace has no serious automated violations', async ({ page }) => {
    await login(page);
    for (const path of ['/app', '/app/library', '/app/workflows', '/app/settings', '/app/security', '/app/admin']) {
      await page.goto(path);
      const results = await new AxeBuilder({ page })
        .withTags(['wcag2a', 'wcag2aa'])
        .analyze();
      const serious = results.violations.filter((item) =>
        ['serious', 'critical'].includes(item.impact ?? ''),
      );
      expect(
        serious.map((item) => `${path}: ${item.id} (${item.nodes.length})`),
      ).toEqual([]);
    }
  });

  test('document tools expose named controls and keyboard focus', async ({ page, baseURL }) => {
    test.skip(!process.env.DOCFORGE_E2E_EMAIL || !baseURL ||
      new URL(baseURL).hostname !== '127.0.0.1', 'Requires an isolated deployment');
    await login(page);
    const request = page.context().request;
    const me = await request.get('/api/v1/auth/me');
    expect(me.status()).toBe(200);
    const upload = await request.post('/api/v1/documents', {
      headers: { 'X-CSRF-Token': (await me.json()).csrf_token },
      multipart: { file: {
        name: 'accessibility-fixture.pdf', mimeType: 'application/pdf',
        buffer: await readFile('e2e/fixtures/sample.pdf'),
      } },
    });
    expect(upload.status()).toBe(201);
    const [{ id }] = (await upload.json()).documents;
    await expect.poll(async () => (await (await request.get(`/api/v1/documents/${id}`)).json()).status)
      .toBe('ready');
    const doc = `/app/documents/${id}`;
    const routes = [
      [doc, '[data-page] canvas'],
      [doc + '/edit', '[role="application"] canvas'],
      [`/app/organize/${id}`, '#root h1'],
      [doc + '/annotations', '#root h1'],
      [`/app/tools/fill_forms?doc=${id}`, '#root h1'],
      [`/app/compare/${id}/${id}`, '[role="region"] canvas'],
    ];
    for (const [route, readySelector] of routes) {
      await page.goto(route);
      await expect(page.locator(readySelector).first()).toBeVisible();
      const results = await new AxeBuilder({ page }).withTags(['wcag2a', 'wcag2aa']).analyze();
      const serious = results.violations.filter((item) =>
        ['serious', 'critical'].includes(item.impact ?? ''));
      expect(serious.flatMap((item) => item.nodes.map((node) =>
        `${route}: ${item.id} ${node.target.join(' ')}`))).toEqual([]);
    }
    const next = page.getByRole('button', { name: /next page|pagina următoare/i });
    await next.focus();
    await page.keyboard.press('Enter');
    await expect(page.getByText('Page 2', { exact: true })).toBeVisible();
  });
});
