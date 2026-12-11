import { expect, type Page } from '@playwright/test';

const email = process.env.DOCFORGE_E2E_EMAIL;
const password = process.env.DOCFORGE_E2E_PASSWORD;

/**
 * Reuses the session saved by global-setup when available. Falls back to an
 * interactive login so the suite still works without global credentials.
 */
export async function login(page: Page) {
  await page.goto('/app');
  if (!page.url().includes('/login')) return;

  await expect(page.locator('input[type="email"]')).toBeVisible();
  await page.locator('input[type="email"]').fill(email!);
  await page.locator('input[type="password"]').fill(password!);
  await page.getByRole('button', { name: /sign in|conectare/i }).click();
  await page.waitForURL(/\/app/);
}
