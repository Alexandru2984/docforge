import { createHmac, randomUUID } from 'node:crypto';
import { expect, test } from '@playwright/test';

function currentTotp(secret: string) {
  const alphabet = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ234567';
  const bits = Array.from(secret, (character) =>
    alphabet.indexOf(character).toString(2).padStart(5, '0')).join('');
  const key = Buffer.from((bits.match(/.{8}/g) ?? []).map((byte) => Number.parseInt(byte, 2)));
  const counter = Buffer.alloc(8);
  counter.writeBigUInt64BE(BigInt(Math.floor(Date.now() / 30_000)));
  const digest = createHmac('sha1', key).update(counter).digest();
  const offset = digest[digest.length - 1] & 15;
  return String((digest.readUInt32BE(offset) & 0x7fffffff) % 1_000_000).padStart(6, '0');
}

test('invitation, password recovery and active two-factor enrollment', async ({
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
    const signIn = () => member.post('/api/v1/auth/login', {
      headers: { Origin: baseURL! }, data: { email, password: newPassword },
    });
    const signedIn = await signIn();
    expect(signedIn.ok()).toBeTruthy();
    const auth = await signedIn.json();
    const memberHeaders = { Origin: baseURL!, 'X-CSRF-Token': auth.csrf_token };
    expect((await member.post('/api/v1/auth/totp/setup', { headers: memberHeaders })).status()).toBe(401);
    const setup = await member.post('/api/v1/auth/totp/setup', {
      headers: memberHeaders, data: { password: newPassword },
    });
    expect(setup.ok()).toBeTruthy();
    const { secret } = await setup.json();
    const enableCode = currentTotp(secret);
    const enabled = await member.post('/api/v1/auth/totp/enable', {
      headers: memberHeaders, data: { code: enableCode },
    });
    expect(enabled.ok()).toBeTruthy();
    const { recovery_codes: recoveryCodes } = await enabled.json();
    expect(recoveryCodes).toHaveLength(10);
    expect((await member.post('/api/v1/auth/totp/setup', {
      headers: memberHeaders, data: { password: newPassword },
    })).status()).toBe(409);
    expect((await member.post('/api/v1/auth/logout', { headers: memberHeaders })).status()).toBe(204);
    const pending = await (await signIn()).json();
    expect(pending.totp_required).toBe(true);
    expect((await member.get('/api/v1/documents')).status()).toBe(403);
    const pendingHeaders = { Origin: baseURL!, 'X-CSRF-Token': pending.csrf_token };
    // The code used to enable 2FA cannot be replayed.
    const replay = await member.post('/api/v1/auth/totp/verify', {
      headers: pendingHeaders, data: { code: enableCode },
    });
    expect(replay.status()).toBe(401);
    const verified = await member.post('/api/v1/auth/totp/verify', {
      headers: pendingHeaders, data: { code: recoveryCodes[0] },
    });
    expect(verified.ok()).toBeTruthy();
    expect((await member.get('/api/v1/documents')).ok()).toBeTruthy();
    const verification = await verified.json();
    const verifiedHeaders = { Origin: baseURL!, 'X-CSRF-Token': verification.csrf_token };
    const remaining = await (await member.get('/api/v1/auth/totp/recovery-codes')).json();
    expect(remaining.remaining).toBe(9);
    expect((await member.post('/api/v1/auth/totp/disable', {
      headers: verifiedHeaders, data: { password: newPassword },
    })).status()).toBe(401);
    expect((await member.post('/api/v1/auth/totp/disable', {
      headers: verifiedHeaders, data: { password: newPassword, code: recoveryCodes[0] },
    })).status()).toBe(401);
    expect((await member.post('/api/v1/auth/totp/disable', {
      headers: verifiedHeaders, data: { password: newPassword, code: recoveryCodes[1] },
    })).ok()).toBeTruthy();
  } finally {
    await member.dispose();
  }
});
