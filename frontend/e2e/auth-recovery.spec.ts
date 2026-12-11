import { randomUUID } from 'node:crypto';
import { expect, test } from '@playwright/test';

test('a valid reset link survives password validation and revokes existing sessions', async ({
  playwright, request, baseURL,
}) => {
  test.skip(!process.env.DOCFORGE_E2E_EMAIL || !baseURL
    || !/^(?:127\.0\.0\.1|localhost)$/.test(new URL(baseURL).hostname),
  'Requires an isolated application with a synthetic administrator');
  const member = await playwright.request.newContext({ baseURL });
  const email = `recovery-${randomUUID()}@example.test`;
  const originalPassword = 'Fixture-Original-123!';
  const newPassword = 'Fixture-Changed-456!';
  try {
    const adminResponse = await request.get('/api/v1/auth/me');
    expect(adminResponse.ok()).toBeTruthy();
    const admin = await adminResponse.json();
    const adminHeaders = { Origin: baseURL!, 'X-CSRF-Token': admin.csrf_token };
    const inviteResponse = await request.post('/api/v1/admin/invitations', {
      headers: adminHeaders, data: { email },
    });
    expect(inviteResponse.status()).toBe(201);
    const { url } = await inviteResponse.json();
    const invite = new URL(url).searchParams.get('invite');
    const registered = await member.post('/api/v1/auth/register', {
      headers: { Origin: baseURL! }, data: { email, password: originalPassword, invite },
    });
    expect(registered.status()).toBe(201);
    const { user } = await registered.json();
    const linkResponse = await request.post(`/api/v1/admin/users/${user.id}/reset-link`, {
      headers: adminHeaders,
    });
    expect(linkResponse.ok()).toBeTruthy();
    const resetLink = await linkResponse.json();
    const token = new URL(resetLink.url).searchParams.get('token');
    const reset = (password: string) => member.post('/api/v1/auth/reset-password', {
      headers: { Origin: baseURL! }, data: { password, token },
    });
    const weak = await reset('weak');
    expect(weak.status()).toBe(400);
    expect((await weak.json()).error.code).toBe('weak_password');
    expect((await reset(newPassword)).ok()).toBeTruthy();
    expect((await member.get('/api/v1/auth/me')).status()).toBe(401);
    expect((await reset(newPassword)).status()).toBe(400);
    expect((await member.post('/api/v1/auth/login', {
      headers: { Origin: baseURL! }, data: { email, password: newPassword },
    })).ok()).toBeTruthy();
  } finally {
    await member.dispose();
  }
});
