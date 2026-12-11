import { mkdir, writeFile } from 'node:fs/promises';
import { request } from '@playwright/test';

const email = process.env.DOCFORGE_E2E_EMAIL;
const password = process.env.DOCFORGE_E2E_PASSWORD;

/**
 * Creates one authenticated session for the whole suite, avoiding repeated
 * login attempts against the rate limiter. Public tests opt out of the saved
 * state explicitly.
 */
export default async function globalSetup() {
  if (!email || !password) return;
  const baseURL = process.env.DOCFORGE_BASE_URL ?? 'http://127.0.0.1:4173';
  const context = await request.newContext({ baseURL });
  const response = await context.post('/api/v1/auth/login', {
    headers: { Origin: baseURL },
    data: { email, password },
  });
  if (!response.ok()) {
    throw new Error(
      `E2E login failed: ${response.status()} ${await response.text()}`,
    );
  }
  const state = await context.storageState();
  await mkdir('e2e/.auth', { recursive: true });
  await writeFile('e2e/.auth/state.json', JSON.stringify(state));
  await context.dispose();
}
