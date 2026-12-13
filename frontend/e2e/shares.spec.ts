import { randomUUID } from 'node:crypto';
import { expect, test } from '@playwright/test';
import { PDFDocument } from 'pdf-lib';

test('share links are revocable, limited and password protected', async ({
  playwright, request, baseURL,
}) => {
  test.skip(!process.env.DOCFORGE_E2E_EMAIL || !baseURL
    || !/^(?:127\.0\.0\.1|localhost)$/.test(new URL(baseURL).hostname),
  'Requires an isolated application with a synthetic administrator');
  const me = await (await request.get('/api/v1/auth/me')).json();
  const headers = { Origin: baseURL!, 'X-CSRF-Token': me.csrf_token as string };
  const source = await PDFDocument.create();
  source.addPage([200, 200]);
  const bytes = Buffer.from(await source.save());
  const upload = await request.post('/api/v1/documents', {
    headers,
    multipart: { file: { name: `share-${randomUUID()}.pdf`, mimeType: 'application/pdf', buffer: bytes } },
  });
  expect(upload.status()).toBe(201);
  const doc = (await upload.json()).documents[0];
  const visitor = await playwright.request.newContext({ baseURL });
  try {
    const created = await request.post(`/api/v1/documents/${doc.id}/shares`, {
      headers, data: { password: 'visitor-pass', max_downloads: 1, expires_in_hours: 1 },
    });
    expect(created.status()).toBe(201);
    const { url, share } = await created.json();
    const token = new URL(url).hash.slice(1);
    expect(token).toMatch(/^[A-Za-z0-9_-]{43}$/);
    const lookup = (password?: string) => visitor.post('/api/v1/public/shares/lookup', {
      headers: { Origin: baseURL! }, data: { token, password },
    });
    expect((await (await lookup()).json()).error.code).toBe('share_password_required');
    expect((await lookup('wrong-pass')).status()).toBe(401);
    expect((await (await lookup('visitor-pass')).json()).downloads_remaining).toBe(1);
    const download = () => visitor.post('/api/v1/public/shares/download', {
      headers: { Origin: baseURL! }, form: { token, password: 'visitor-pass' },
    });
    const first = await download();
    expect(first.status()).toBe(200);
    expect(Buffer.compare(await first.body(), bytes)).toBe(0);
    expect((await download()).status()).toBe(410);
    expect((await request.delete(`/api/v1/shares/${share.id}`, { headers })).status()).toBe(204);
    expect((await lookup('visitor-pass')).status()).toBe(404);
  } finally {
    await visitor.dispose();
    await request.delete(`/api/v1/documents/${doc.id}`, { headers });
  }
});
