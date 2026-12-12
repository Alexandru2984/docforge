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
    return { member, headers: { 'X-CSRF-Token': session.csrf_token } };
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
    const { member: owner, headers } = await invite();
    const { member: other, headers: otherHeaders } = await invite();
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
    const draft: string = (await draftResponse.json()).draft.id;
    const organizer = { sources: [id], pages: [{ documentId: id, source: 1 }] };
    expect((await owner.put(doc + '/organizer-draft', { headers, data: { payload: organizer } })).status()).toBe(200);
    const steps = [{ kind: 'compress', mode: 'each', params: { preset: 'balanced' } }];
    const saved = await owner.post(api + '/workflows', { headers, data: { name: 'Private workflow', steps } });
    expect(saved.status()).toBe(201);
    const workflow = `${api}/workflows/${(await saved.json()).workflow.id}`;

    const reads = [doc, doc + '/file', doc + '/thumb', doc + '/metadata',
      doc + '/versions', doc + '/drafts', doc + '/organizer-draft', `${api}/drafts/${draft}`,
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
    expect((await other.patch(`${api}/drafts/${draft}`, { headers: otherHeaders, data: { name: 'Changed' } })).status()).toBe(404);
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
    expect((await owner.delete(`${api}/auth/api-tokens/${match.id}`, { headers })).status()).toBe(204);
    expect((await docsRead.get(doc)).status()).toBe(401);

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
  } finally {
    await Promise.all(contexts.map((context) => context.dispose()));
  }
});
