import { fakeFetch, type FakeReply } from '../../test/fakeFetch';
import { ApiError, createApiClient, type ApiClient } from './client';
import type { PulledRecord, WebWrite } from './types';

const ID = '0123456789abcdef0123456789abcdef';

function client(...replies: FakeReply[]) {
  const fake = fakeFetch(...replies);
  const onUnauthorized = vi.fn();
  return { api: createApiClient({ fetch: fake.fetch, onUnauthorized }), calls: fake.calls, onUnauthorized };
}

function failure(status: number, error: string, extra: Record<string, unknown> = {}): FakeReply {
  return { status, json: { error, detail: `${error} detail`, ...extra } };
}

async function rejection(promise: Promise<unknown>): Promise<ApiError> {
  const error: unknown = await promise.then(
    () => expect.fail('the call succeeded'),
    (reason: unknown) => reason,
  );
  expect(error).toBeInstanceOf(ApiError);
  return error as ApiError;
}

test('writes send JSON and return the stored records', async () => {
  const write: WebWrite = { id: ID, kind: 'exercise', hidden: false, data: { name: 'Squat' }, base_change_no: 0 };
  const stored: PulledRecord = {
    id: ID,
    kind: 'exercise',
    changed_at_ms: 1,
    approx: false,
    writer: ID,
    hidden: false,
    data: { name: 'Squat' },
    change_no: 23,
  };
  const { api, calls } = client({ json: { records: [stored], db_id: ID } });

  await expect(api.writeRecords([write])).resolves.toEqual({ records: [stored], db_id: ID });
  expect(calls).toEqual([
    {
      url: '/api/v1/records',
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      credentials: 'same-origin',
      body: { records: [write] },
    },
  ]);
});

test('every route has its method, path and body', async () => {
  const account = { username: 'owner', password: 'secret1' };
  const passwords = { current_password: 'secret1', new_password: 'secret2' };
  const routes: [(api: ApiClient) => Promise<unknown>, string, unknown?][] = [
    [(api) => api.health(), 'GET /api/v1/health'],
    [(api) => api.setupStatus(), 'GET /api/v1/setup'],
    [(api) => api.setup({ ...account, setup_token: 't' }), 'POST /api/v1/setup', { ...account, setup_token: 't' }],
    [(api) => api.login(account), 'POST /api/v1/login', account],
    [(api) => api.logout(), 'POST /api/v1/logout'],
    [(api) => api.me(), 'GET /api/v1/me'],
    [(api) => api.accounts(), 'GET /api/v1/accounts'],
    [(api) => api.createAccount(account), 'POST /api/v1/accounts', account],
    [(api) => api.removeAccount('a/b'), 'DELETE /api/v1/accounts/a%2Fb'],
    [(api) => api.changePassword(passwords), 'POST /api/v1/password', passwords],
    [(api) => api.devices(), 'GET /api/v1/devices'],
    [(api) => api.revokeDevice(7), 'DELETE /api/v1/devices/7'],
    [(api) => api.issuePairingCode(), 'POST /api/v1/pairing-codes'],
    [(api) => api.changes(0), 'GET /api/v1/changes?since=0'],
    [(api) => api.changes(5, 500), 'GET /api/v1/changes?since=5&limit=500'],
  ];
  for (const [call, line, body] of routes) {
    const { api, calls } = client({ json: {} });
    await call(api);
    expect(`${calls[0]!.method} ${calls[0]!.url}`).toBe(line);
    expect(calls[0]!.body).toEqual(body);
    expect(calls[0]!.headers['content-type']).toBe(body === undefined ? undefined : 'application/json');
    expect(calls[0]!.credentials).toBe('same-origin');
  }
});

test('lists are unwrapped and an empty answer is nothing', async () => {
  const device = { id: 1, name: 'board', created_at_ms: 1, last_seen_ms: null, revoked: false };
  const { api } = client({ json: { accounts: ['owner'] } }, { json: { devices: [device] } }, { status: 204 });
  await expect(api.accounts()).resolves.toEqual(['owner']);
  await expect(api.devices()).resolves.toEqual([device]);
  await expect(api.logout()).resolves.toBeUndefined();
});

test('a base URL goes before the path', async () => {
  const fake = fakeFetch({ json: {} });
  await createApiClient({ baseUrl: 'http://127.0.0.1:1', fetch: fake.fetch }).health();
  expect(fake.calls[0]!.url).toBe('http://127.0.0.1:1/api/v1/health');
});

test('without a given fetch the global one is used', async () => {
  const fake = fakeFetch({ json: { username: 'owner' } });
  vi.stubGlobal('fetch', fake.fetch);
  try {
    await expect(createApiClient().me()).resolves.toEqual({ username: 'owner' });
  } finally {
    vi.unstubAllGlobals();
  }
});

test('error bodies become ApiErrors with their index', async () => {
  const { api } = client(failure(409, 'stale', { index: 1 }));
  const error = await rejection(api.writeRecords([]));
  expect(error).toMatchObject({ status: 409, code: 'stale', detail: 'stale detail', index: 1 });
});

test('a busy server is its own error, not a wrong password', async () => {
  const { api, onUnauthorized } = client(failure(503, 'busy'));
  const error = await rejection(api.login({ username: 'owner', password: 'secret1' }));
  expect(error).toMatchObject({ status: 503, code: 'busy' });
  expect(error.index).toBeUndefined();
  expect(onUnauthorized).not.toHaveBeenCalled();
});

test('a failed fetch is offline', async () => {
  const { api } = client(new TypeError('fetch failed'));
  expect(await rejection(api.me())).toMatchObject({ status: 0, code: 'offline' });
});

test('an answer that is not the server’s is bad_reply', async () => {
  const { api } = client({ status: 502, text: '<html>proxy</html>' }, { text: '<html>portal</html>' });
  expect(await rejection(api.me())).toMatchObject({ status: 502, code: 'bad_reply' });
  expect(await rejection(api.me())).toMatchObject({ status: 200, code: 'bad_reply' });
});

test('a 401 unauthorized calls onUnauthorized; bad_login does not', async () => {
  const { api, onUnauthorized } = client(
    failure(401, 'unauthorized'),
    failure(401, 'bad_login'),
    failure(401, 'bad_setup_token'),
    failure(401, 'unauthorized'),
  );
  await rejection(api.me());
  expect(onUnauthorized).toHaveBeenCalledTimes(1);
  await rejection(api.login({ username: 'owner', password: 'secret2' }));
  await rejection(api.setup({ username: 'owner', password: 'secret1', setup_token: 'wrong' }));
  expect(onUnauthorized).toHaveBeenCalledTimes(1);
  await rejection(api.changePassword({ current_password: 'secret1', new_password: 'secret2' }));
  expect(onUnauthorized).toHaveBeenCalledTimes(2);
});

test('stats queries send range and today', async () => {
  const q = { range: '1y', today: '2026-12-24' } as const;
  const { api, calls } = client({ json: {} }, { json: {} }, { json: {} }, { json: {} });
  await api.trainingDays(q);
  await api.muscleGroups(q);
  await api.exerciseList(q);
  await api.exerciseSeries(ID, q);
  expect(calls.map((call) => `${call.method} ${call.url}`)).toEqual([
    'GET /api/v1/stats/training-days?range=1y&today=2026-12-24',
    'GET /api/v1/stats/muscle-groups?range=1y&today=2026-12-24',
    'GET /api/v1/stats/exercises?range=1y&today=2026-12-24',
    `GET /api/v1/stats/exercises/${ID}?range=1y&today=2026-12-24`,
  ]);
});
