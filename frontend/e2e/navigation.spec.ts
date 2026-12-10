import { test, expect } from '@playwright/test';

const email = process.env.DOCFORGE_E2E_EMAIL;
const password = process.env.DOCFORGE_E2E_PASSWORD;

test.describe('DocForge authenticated navigation', () => {
  test.skip(!email || !password, 'credentials not configured');

  test('all main screens render without page errors', async ({ page }) => {
    const pageErrors: string[] = [];
    page.on('pageerror', (error) => pageErrors.push(error.message));
    await page.goto('/login');
    await page.locator('input[type="email"]').fill(email!);
    await page.locator('input[type="password"]').fill(password!);
    await page.getByRole('button', { name: /sign in|conectare/i }).click();
    await page.waitForURL(/\/app/);

    for (const path of [
      '/app',
      '/app/library',
      '/app/tools',
      '/app/tools/compress',
      '/app/jobs',
      '/app/settings',
      '/app/security',
      '/app/admin',
    ]) {
      await page.goto(path);
      await page.waitForTimeout(700);
      await expect(page.locator('body')).toBeVisible();
    }
    expect(pageErrors).toEqual([]);
  });
});
