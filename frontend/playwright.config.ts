import { defineConfig } from '@playwright/test';

const requestedBrowser = process.env.DOCFORGE_E2E_BROWSER;
const browserName = requestedBrowser === 'firefox' || requestedBrowser === 'webkit'
  ? requestedBrowser
  : 'chromium';

export default defineConfig({
  testDir: './e2e',
  globalSetup: './e2e/global-setup.ts',
  timeout: 120_000,
  expect: { timeout: 15_000 },
  fullyParallel: false,
  workers: 1,
  reporter: [['list']],
  use: {
    browserName,
    baseURL: process.env.DOCFORGE_BASE_URL ?? 'http://127.0.0.1:4173',
    headless: true,
    viewport: { width: 1440, height: 960 },
    trace: 'retain-on-failure',
    screenshot: 'only-on-failure',
    storageState: process.env.DOCFORGE_E2E_EMAIL
      ? 'e2e/.auth/state.json'
      : undefined,
  },
});
