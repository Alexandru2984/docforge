import { randomUUID } from 'node:crypto';
import { readFile } from 'node:fs/promises';
import { expect, test, type APIRequestContext } from '@playwright/test';

const api = '/api/v1';
const password = 'Synthetic-Matrix-123!';

test('private resources and API scopes respect ownership and role boundaries', async ({
  baseURL, playwright, request: admin,
}) => {
  test.skip(!process.env.DOCFORGE_E2E_EMAIL || !baseURL
    || !/^(?:127\.0\.0\.1|localhost)$/.test(new URL(baseURL).hostname),
  'Requires an isolated application with a synthetic administrator');
  const origin = baseURL!;
  const contexts: APIRequestContext[] = [];
  const adminMe = await admin.get(api + '/auth/me');
  expect(adminMe.status()).toBe(200);
  const adminHeaders = { Origin: origin, 'X-CSRF-Token': (await adminMe.json()).csrf_token };
  const makeContext = async (extraHTTPHeaders = { Origin: origin }) => {
    const context = await playwright.request.newContext({
      baseURL, extraHTTPHeaders, storageState: { cookies: [], origins: [] },
    });
    contexts.push(context);
    return context;
  };
  const invite = async () => {
    const email = `authorization-${randomUUID()}@example.test`;
    const invited = await admin.post(api + '/admin/invitations', { headers: adminHeaders, data: { email } });
    expect(invited.status()).toBe(201);
    const code = new URL((await invited.json()).url).searchParams.get('invite');
    const member = await makeContext();
    const response = await member.post(api + '/auth/register', { data: { email, password, invite: code } });
    expect(response.status()).toBe(201);
    const session = await response.json();
    return { member, headers: { 'X-CSRF-Token': session.csrf_token }, email, userId: session.user.id as string };
  };
  const mint = async (client: APIRequestContext, headers: Record<string, string>, scopes: string[]) => {
    const response = await client.post(api + '/auth/api-tokens', {
      headers, data: { name: scopes.join(' '), scopes },
    });
    expect(response.status()).toBe(201);
    const { token, prefix } = await response.json();
    return {
      client: await makeContext({ Origin: origin, Authorization: `Bearer ${token}` }),
      prefix,
    };
  };

  try {
    const { member: owner, headers, email } = await invite();
    const { member: other, headers: otherHeaders, userId: otherId } = await invite();
    const anonymous = await makeContext();
    const upload = async () => {
      const fixture = await readFile('e2e/fixtures/sample.pdf');
      const response = await owner.post(api + '/documents', {
        headers,
        multipart: { file: { name: `matrix-${randomUUID()}.pdf`, mimeType: 'application/pdf', buffer: fixture } },
      });
      expect(response.status()).toBe(201);
      const id: string = (await response.json()).documents[0].id;
      await expect.poll(async () => (await (await owner.get(`${api}/documents/${id}`)).json()).status)
        .toBe('ready');
      return id;
    };
    const id = await upload();
    const second = await upload();
    const doc = `${api}/documents/${id}`;
    const folderResponse = await owner.post(api + '/folders', { headers, data: { name: 'Private fixture folder' } });
    expect(folderResponse.status()).toBe(201);
    const folder: string = (await folderResponse.json()).id;
    const tagged = await owner.patch(doc, { headers, data: { folder_id: folder, tags: ['private-fixture'] } });
    expect(tagged.status()).toBe(200);
    expect((await tagged.json()).tags).toContain('private-fixture');

    const draftResponse = await owner.post(doc + '/drafts', {
      headers, data: { name: 'Private fixture draft', payload: { pages: { '1': [] } } },
    });
    expect(draftResponse.status()).toBe(201);
    const savedDraft = (await draftResponse.json()).draft;
    const draft = `${api}/drafts/${savedDraft.id}`;
    const organizer = { sources: [id], pages: [{ documentId: id, source: 1 }] };
    expect((await owner.put(doc + '/organizer-draft', { headers, data: { payload: organizer } })).status()).toBe(200);
    const steps = [{ kind: 'compress', mode: 'each', params: { preset: 'balanced' } }];
    const saved = await owner.post(api + '/workflows', { headers, data: { name: 'Private workflow', steps } });
    expect(saved.status()).toBe(201);
    const workflow = `${api}/workflows/${(await saved.json()).workflow.id}`;

    const reads = [doc, doc + '/file', doc + '/thumb', doc + '/metadata',
      doc + '/versions', doc + '/drafts', doc + '/organizer-draft', draft,
      workflow, workflow + '/runs'];
    for (const route of reads) {
      expect((await owner.get(route)).status(), route).toBe(200);
      expect((await other.get(route)).status(), route).toBe(404);
      expect((await admin.get(route)).status(), route).toBe(404);
      expect((await anonymous.get(route)).status(), route).toBe(401);
    }
    const asset = await owner.get(doc + '/file');
    expect((await asset.body()).subarray(0, 5).toString()).toBe('%PDF-');
    expect((await other.get(api + '/folders')).status()).toBe(200);
    expect(JSON.stringify(await (await other.get(api + '/folders')).json())).not.toContain(folder);
    expect((await other.patch(`${api}/folders/${folder}`, { headers: otherHeaders, data: { name: 'Changed' } })).status()).toBe(404);
    expect((await admin.patch(doc, { headers: adminHeaders, data: { tags: ['changed'] } })).status()).toBe(404);
    expect((await other.patch(draft, { headers: otherHeaders, data: { name: 'Changed' } })).status()).toBe(404);
    expect((await other.put(doc + '/organizer-draft', { headers: otherHeaders, data: { payload: organizer } })).status()).toBe(404);
    expect((await other.post(`${doc}/versions/${id}/restore`, { headers: otherHeaders })).status()).toBe(404);
    expect((await other.post(workflow + '/run', { headers: otherHeaders, data: { document_ids: [id] } })).status()).toBe(404);

    const { client: docsRead, prefix } = await mint(owner, headers, ['documents:read']);
    const { client: docsWrite } = await mint(owner, headers, ['documents:write']);
    const { client: jobsRead } = await mint(owner, headers, ['jobs:read']);
    const { client: jobsWrite } = await mint(owner, headers, ['jobs:write']);
    const { client: adminToken } = await mint(admin, adminHeaders, ['documents:read', 'documents:write', 'jobs:read', 'jobs:write']);
    expect((await owner.post(api + '/auth/api-tokens', {
      headers, data: { name: 'Unknown scope', scopes: ['admin'] },
    })).status()).toBe(400);
    expect((await docsRead.get(doc + '/file')).status()).toBe(200);
    expect((await docsRead.patch(doc, { data: { tags: [] } })).status()).toBe(403);
    expect((await docsRead.patch(`${api}/folders/${folder}`, { data: { name: 'Denied' } })).status()).toBe(403);
    expect((await docsRead.delete(`${api}/folders/${folder}`)).status()).toBe(403);
    expect((await docsWrite.patch(`${api}/folders/${folder}`, { data: { name: 'Renamed' } })).status()).toBe(200);
    expect((await docsWrite.patch(doc, { data: { tags: ['updated'] } })).status()).toBe(200);
    expect((await docsWrite.get(doc)).status()).toBe(403);
    expect((await jobsRead.get(doc)).status()).toBe(403);
    expect((await adminToken.get(doc)).status()).toBe(404);
    expect((await docsRead.post(api + '/workflows/validate', { data: { document_ids: [id], steps } })).status()).toBe(200);
    expect((await jobsWrite.post(api + '/workflows/validate', { data: { document_ids: [id], steps } })).status()).toBe(403);
    expect((await jobsRead.post(api + '/batch', { data: { kind: 'compress', document_ids: [id] } })).status()).toBe(403);
    const mutations = [
      { method: 'DELETE', url: `${api}/folders/${folder}`, status: 204 },
      { method: 'PATCH', url: draft, data: { name: 'Updated fixture', version: savedDraft.version }, status: 200 },
      { method: 'POST', url: draft + '/duplicate', status: 201 },
      { method: 'DELETE', url: draft, status: 204 },
      { method: 'PUT', url: doc + '/organizer-draft', data: { payload: organizer }, status: 200 },
      { method: 'DELETE', url: doc + '/organizer-draft', status: 204 },
      { method: 'POST', url: `${doc}/versions/${id}/restore`, status: 201 },
      { method: 'POST', url: `${doc}/versions/${id}/duplicate`, status: 201 },
      { method: 'PATCH', url: workflow, data: { name: 'Updated workflow' }, status: 200 },
      { method: 'POST', url: workflow + '/duplicate', status: 201 },
    ];
    for (const { method, url, data, status } of mutations) {
      expect((await docsRead.fetch(url, { method, data })).status(), method + ' ' + url).toBe(403);
      expect((await other.fetch(url, { method, data, headers: otherHeaders })).status(), method + ' ' + url).toBe(404);
      expect((await admin.fetch(url, { method, data, headers: adminHeaders })).status(), method + ' ' + url).toBe(404);
      expect((await docsWrite.fetch(url, { method, data })).status(), method + ' ' + url).toBe(status);
    }

    const settings = api + '/admin/settings';
    const adminUser = `${api}/admin/users/${otherId}`;
    const role = { role: 'admin' };
    const currentSettings = await admin.get(settings);
    expect(currentSettings.status()).toBe(200);
    const { max_pages: maxPages } = await currentSettings.json();
    for (const [client, auth] of [[owner, headers], [adminToken, {}]] as const) {
      expect((await client.get(settings)).status()).toBe(403);
      expect((await client.patch(settings, { headers: auth, data: { max_pages: maxPages } })).status()).toBe(403);
      expect((await client.patch(adminUser, { headers: auth, data: role })).status()).toBe(403);
      expect((await client.post(adminUser + '/reset-link', { headers: auth })).status()).toBe(403);
    }
    expect((await admin.patch(settings, { headers: adminHeaders, data: {
      max_pages: maxPages - 1, zz_unknown_setting: true,
    } })).status()).toBe(400);
    expect((await (await admin.get(settings)).json()).max_pages).toBe(maxPages);
    expect((await admin.patch(settings, { headers: adminHeaders, data: { max_pages: maxPages } })).status()).toBe(200);
    expect((await admin.patch(adminUser, { headers: adminHeaders, data: { storage_quota_bytes: 10485760 } })).status()).toBe(200);
    expect((await admin.post(adminUser + '/verify-email', { headers: adminHeaders })).status()).toBe(200);
    expect((await admin.post(adminUser + '/reset-link', { headers: adminHeaders })).status()).toBe(200);

    expect((await admin.get(api + '/admin/stats')).status()).toBe(200);
    expect((await adminToken.get(api + '/admin/stats')).status()).toBe(403);
    expect((await owner.get(api + '/admin/stats')).status()).toBe(403);
    expect((await owner.get(api + '/auth/sessions')).status()).toBe(200);
    expect((await docsWrite.get(api + '/auth/sessions')).status()).toBe(403);
    expect((await docsWrite.patch(api + '/auth/profile', { data: { display_name: 'Denied' } })).status()).toBe(403);
    expect((await docsWrite.get(api + '/auth/api-tokens')).status()).toBe(403);
    const tokenList = await owner.get(api + '/auth/api-tokens');
    const match = (await tokenList.json()).tokens.find((entry: { prefix: string }) => entry.prefix === prefix);
    expect(match.scopes).toEqual(['documents:read']);
    expect((await other.delete(`${api}/auth/api-tokens/${match.id}`, { headers: otherHeaders })).status()).toBe(404);

    const accepted = [
      ['batch', await jobsWrite.post(api + '/batch', { data: { kind: 'compress', document_ids: [id] } })],
      ['compare', await jobsWrite.post(api + '/jobs', { data: { kind: 'compare', document_ids: [id, second] } })],
      ['pdfa', await jobsWrite.post(api + '/jobs', { data: { kind: 'pdfa', document_ids: [id], params: { profile: '2b' } } })],
    ] as const;
    for (const [kind, response] of accepted) {
      expect(response.status(), kind).toBe(201);
      const route = `${api}/jobs/${(await response.json()).job.id}`;
      expect((await jobsWrite.get(route)).status()).toBe(403);
      await expect.poll(async () => {
        const { job } = await (await jobsRead.get(route)).json();
        return job.status;
      }, { timeout: 45_000 }).toBe('succeeded');
      for (const suffix of ['', '/outputs', '/download']) {
        expect((await jobsRead.get(route + suffix)).status(), kind + suffix).toBe(200);
        expect((await other.get(route + suffix)).status(), kind + suffix).toBe(404);
        expect((await admin.get(route + suffix)).status(), kind + suffix).toBe(404);
      }
      if (kind === 'pdfa') {
        const { documents } = await (await jobsRead.get(route + '/outputs')).json();
        const report = documents.find((output: { mime: string }) => output.mime === 'text/plain');
        expect(report).toBeTruthy();
        const reportRoute = `${api}/documents/${report.id}/text`;
        expect((await owner.get(reportRoute)).status()).toBe(200);
        expect((await other.get(reportRoute)).status()).toBe(404);
        expect((await admin.get(reportRoute)).status()).toBe(404);
      }
      expect((await other.post(route + '/cancel', { headers: otherHeaders })).status()).toBe(404);
      if (kind === 'batch') {
        const { documents } = await (await jobsRead.get(route + '/outputs')).json();
        expect(documents).toHaveLength(1);
        const output = `${api}/documents/${documents[0].id}`;
        expect((await owner.delete(output, { headers })).status()).toBe(204);
        expect((await owner.get(output + '/file')).status()).toBe(404);
        expect((await jobsRead.get(route + '/download')).status()).toBe(404);
        expect((await other.post(output + '/restore', { headers: otherHeaders })).status()).toBe(404);
        expect((await owner.post(output + '/restore', { headers })).status()).toBe(200);
        expect((await jobsRead.get(route + '/download')).status()).toBe(200);
      }
    }
    const run = await jobsWrite.post(workflow + '/run', { data: { document_ids: [id] } });
    expect(run.status()).toBe(201);
    const workflowJob = `${api}/jobs/${(await run.json()).job.id}`;
    expect((await docsRead.post(workflow + '/run', { data: { document_ids: [id] } })).status()).toBe(403);
    expect((await docsWrite.post(workflow + '/run', { data: { document_ids: [id] } })).status()).toBe(403);
    expect((await jobsWrite.get(workflow + '/runs')).status()).toBe(403);
    expect((await jobsRead.get(workflow + '/runs')).status()).toBe(200);
    expect((await jobsRead.post(workflowJob + '/cancel')).status()).toBe(403);
    expect((await jobsWrite.post(workflowJob + '/cancel')).status()).toBe(200);
    expect((await other.delete(workflow, { headers: otherHeaders })).status()).toBe(404);
    expect((await admin.delete(workflow, { headers: adminHeaders })).status()).toBe(404);
    expect((await docsWrite.delete(workflow)).status()).toBe(204);
    expect((await owner.delete(`${api}/auth/api-tokens/${match.id}`, { headers })).status()).toBe(204);
    expect((await docsRead.get(doc)).status()).toBe(401);

    const secondDoc = `${api}/documents/${second}`;
    expect((await docsWrite.delete(secondDoc + '/permanent')).status()).toBe(409);
    expect((await docsWrite.delete(secondDoc)).status()).toBe(204);
    expect((await other.delete(secondDoc + '/permanent', { headers: otherHeaders })).status()).toBe(404);
    expect((await admin.delete(secondDoc + '/permanent', { headers: adminHeaders })).status()).toBe(404);
    expect((await docsWrite.delete(secondDoc + '/permanent')).status()).toBe(204);
    expect((await owner.get(secondDoc)).status()).toBe(404);

    const secondary = await makeContext();
    expect((await secondary.post(api + '/auth/login', { data: { email, password } })).status()).toBe(200);
    const sessions = (await (await owner.get(api + '/auth/sessions')).json()).sessions;
    const sessionId: string = sessions.find((session: { current: boolean }) => !session.current).id;
    const sessionRoute = `${api}/auth/sessions/${sessionId}`;
    expect((await other.delete(sessionRoute, { headers: otherHeaders })).status()).toBe(404);
    expect((await admin.delete(sessionRoute, { headers: adminHeaders })).status()).toBe(404);
    expect((await docsWrite.delete(sessionRoute)).status()).toBe(403);
    expect((await owner.delete(sessionRoute, { headers })).status()).toBe(204);
    expect((await secondary.get(api + '/auth/me')).status()).toBe(401);
    expect((await owner.patch(api + '/auth/profile', { headers, data: { display_name: 'Synthetic account' } })).status()).toBe(200);
    expect((await docsWrite.delete(api + '/auth/account', { data: { password } })).status()).toBe(403);
    expect((await admin.delete(api + '/auth/account', {
      headers: adminHeaders, data: { password: process.env.DOCFORGE_E2E_PASSWORD },
    })).status()).toBe(409);
    expect((await owner.delete(api + '/auth/account', { headers, data: { password } })).status()).toBe(204);
    expect((await owner.get(api + '/auth/me')).status()).toBe(401);
    expect((await jobsRead.get(api + '/jobs')).status()).toBe(401);
  } finally {
    await Promise.all(contexts.map((context) => context.dispose()));
  }
});
