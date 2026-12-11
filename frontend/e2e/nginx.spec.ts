import { test, expect } from '@playwright/test';

test.describe('DocForge production-like static serving', () => {
  test('public routes, MIME types, headers and API proxy work', async ({ request }) => {
    const root = await request.get('/');
    expect(root.status()).toBe(200);
    expect(root.headers()['content-type']).toContain('text/html');
    expect(root.headers()['x-content-type-options']).toBe('nosniff');
    expect(root.headers()['x-frame-options']).toBe('DENY');
    const html = await root.text();
    expect(html).toContain('id="seo-fallback"');
    expect(html).toMatch(/<title>[^<]+<\/title>/);
    const asset = html.match(/src="(\/assets\/[^"]+\.js)"/)?.[1];
    expect(asset).toBeTruthy();
    const assetResponse = await request.get(asset!);
    expect(assetResponse.status()).toBe(200);
    expect(assetResponse.headers()['content-type']).toMatch(/javascript/);

    const english = await request.get('/tools/merge-pdf');
    expect(english.status()).toBe(200);
    expect(english.headers()['content-type']).toContain('text/html');
    expect(english.headers()['x-robots-tag']).toContain('index');
    expect(await english.text()).toContain('Merge PDF files online');

    const romanian = await request.get('/ro/tools/merge-pdf');
    expect(romanian.status()).toBe(200);
    expect(await romanian.text()).toContain('Combină fișiere PDF');
    expect(await romanian.text()).toContain('hreflang="en"');

    for (const [route, heading] of [
      ['/ro', 'Documente, fără compromisuri.'],
      ['/ro/help', 'Ajutor și documentație'],
      ['/ro/privacy', 'Confidențialitate'],
    ]) {
      const localized = await request.get(route);
      expect(localized.status()).toBe(200);
      const body = await localized.text();
      expect(body).toContain('<html lang="ro">');
      expect(body).toContain(heading);
    }

    const missingPage = await request.get('/ro/tools/unknown-docforge-tool');
    expect(missingPage.status()).toBe(404);
    expect(missingPage.headers()['x-robots-tag']).toContain('noindex');
    const missingAsset = await request.get('/assets/docforge-missing.mjs');
    expect(missingAsset.status()).toBe(404);
    expect(await missingAsset.text()).not.toContain('id="root"');

    const app = await request.get('/app');
    expect(app.status()).toBe(200);
    expect(app.headers()['x-robots-tag']).toContain('noindex');

    const api = await request.get('/api/v1/capabilities');
    expect(api.status()).toBe(200);
    expect(api.headers()['content-type']).toContain('application/json');
    expect((await api.json()).name).toBe('DocForge');
  });

  test('public pages remain readable without JavaScript and switch by URL', async ({ browser, page }) => {
    const noScript = await browser.newContext({ javaScriptEnabled: false });
    try {
      const tools = await noScript.newPage();
      await tools.goto('/ro/tools');
      await expect(tools.getByRole('link', { name: /Combină fișiere PDF/i }).first()).toBeVisible();
    } finally {
      await noScript.close();
    }
    await page.goto('/tools/merge-pdf');
    await page.getByRole('button', { name: 'Change language' }).click();
    await expect(page).toHaveURL(/\/ro\/tools\/merge-pdf$/);
    await expect(page.locator('html')).toHaveAttribute('lang', 'ro');
    await expect(page.locator('#seo-fallback')).toHaveCount(0);
    await page.getByRole('button', { name: 'Schimbă limba' }).click();
    await expect(page).toHaveURL(/\/tools\/merge-pdf$/);
    await expect(page.locator('html')).toHaveAttribute('lang', 'en');
  });
});
