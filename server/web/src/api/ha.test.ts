import { fakeFetch, type FakeReply } from '../../test/fakeFetch';
import { resetServerClockForTest } from '../model/serverClock';
import { ApiError } from './client';
import { createHaApi } from './ha';

function client(...replies: FakeReply[]) {
  const fake = fakeFetch(...replies);
  const onUnauthorized = vi.fn();
  return { ha: createHaApi({ fetch: fake.fetch, onUnauthorized }), calls: fake.calls, onUnauthorized };
}

afterEach(() => resetServerClockForTest());

const status = { status: 'connected', url: 'http://192.168.1.20:8123', username: 'anna', from_env: false, env_login: false, env_username: null, env_login_blocked: false, env_error: null };

test('every Home Assistant route has its method, path and body', async () => {
  const { ha, calls } = client(
    { json: status },
    { json: { result: 'two_factor' } },
    { json: { result: 'logged_in' } },
    { status: 204 },
    { json: { options: [], fetched_at_ms: 5 } },
    { json: { options: [], fetched_at_ms: 6 } },
    { status: 204 },
  );
  await expect(ha.status()).resolves.toEqual(status);
  await expect(ha.login('192.168.1.20', 'anna', 'pw secret')).resolves.toEqual({ result: 'two_factor' });
  await expect(ha.sendCode('482913')).resolves.toEqual({ result: 'logged_in' });
  await expect(ha.logout()).resolves.toBeUndefined();
  await expect(ha.options('media_player')).resolves.toEqual({ options: [], fetched_at_ms: 5 });
  await expect(ha.options('light', true)).resolves.toEqual({ options: [], fetched_at_ms: 6 });
  await expect(ha.act({ action: 'trigger', entity_id: 'script.workout_music' })).resolves.toBeUndefined();
  expect(calls.map(({ url, method, body }) => [method, url, body])).toEqual([
    ['GET', '/api/v1/ha', undefined],
    ['POST', '/api/v1/ha/login', { url: '192.168.1.20', username: 'anna', password: 'pw secret' }],
    ['POST', '/api/v1/ha/login/code', { code: '482913' }],
    ['DELETE', '/api/v1/ha/session', undefined],
    ['GET', '/api/v1/ha/options?kind=media_player', undefined],
    ['GET', '/api/v1/ha/options?kind=light&refresh=1', undefined],
    ['POST', '/api/v1/ha/actions', { action: 'trigger', entity_id: 'script.workout_music' }],
  ]);
});

test('the password goes only in the body, never in the URL', async () => {
  const { ha, calls } = client({ json: { result: 'logged_in' } });
  await ha.login('http://ha.local:8123', 'anna', 'p@ss/word?');
  expect(calls[0]!.url).toBe('/api/v1/ha/login');
  expect(calls[0]!.url).not.toContain('p@ss');
});

test("a refusal is the server's code; a 401 is the web session's end", async () => {
  const { ha, onUnauthorized } = client(
    { status: 401, json: { error: 'wrong_login', detail: 'Wrong user name or password' } },
    { status: 401, json: { error: 'unauthorized', detail: 'session ended' } },
  );
  const wrong = await ha.login('h', 'u', 'p').catch((e: unknown) => e);
  expect(wrong).toBeInstanceOf(ApiError);
  expect((wrong as ApiError).code).toBe('wrong_login');
  expect(onUnauthorized).not.toHaveBeenCalled();
  await ha.status().catch(() => {});
  expect(onUnauthorized).toHaveBeenCalledOnce();
});
