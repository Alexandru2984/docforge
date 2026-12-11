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
});
