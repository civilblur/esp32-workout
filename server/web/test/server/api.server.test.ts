/** The client against a real `workoutd` (the harness). One server for the file: the tests run in order. */
import { randomBytes } from 'node:crypto';
import { ApiError, createApiClient, type ApiClient } from '../../src/api/client';
import type { StatsQuery, WebWrite } from '../../src/api/types';
import { localExerciseList, localExerciseSeries, localMuscleGroups, localTrainingDays } from '../../src/model/localStats';
import { buildSnapshot } from '../../src/model/replica';
import { BASE_URL, jarFetch, SETUP_TOKEN } from './harness';

const OWNER = { username: 'owner', password: 'secret1' };
const TODAY: StatsQuery = { range: '1y', today: '2026-12-24' };

let onUnauthorized = 0;
const api = newClient();

function newClient(): ApiClient {
  return createApiClient({ baseUrl: BASE_URL, fetch: jarFetch(), onUnauthorized: () => (onUnauthorized += 1) });
}

function newId(): string {
  return randomBytes(16).toString('hex');
}

function exercise(id: string, name: string, base = 0): WebWrite {
  const data = { name, primary: 'quads', secondary: ['glutes'], equipment: 'barbell' };
  return { id, kind: 'exercise', hidden: false, data, base_change_no: base };
}

async function rejection(promise: Promise<unknown>): Promise<ApiError> {
  const error: unknown = await promise.then(
    () => expect.fail('the call succeeded'),
    (reason: unknown) => reason,
  );
  expect(error).toBeInstanceOf(ApiError);
  return error as ApiError;
}

test('setup, then me', async () => {
  await expect(api.health()).resolves.toMatchObject({ ok: true });
  await expect(api.setupStatus()).resolves.toEqual({ needs_setup: true });
  await expect(api.setup({ ...OWNER, setup_token: SETUP_TOKEN })).resolves.toEqual({ username: 'owner', expires_at_ms: expect.any(Number) });
  await expect(api.me()).resolves.toEqual({ username: 'owner', expires_at_ms: expect.any(Number) });
  await expect(api.setupStatus()).resolves.toEqual({ needs_setup: false });
});

test('a wrong password is bad_login', async () => {
  const before = onUnauthorized;
  const error = await rejection(newClient().login({ ...OWNER, password: 'secret2' }));
  expect(error).toMatchObject({ status: 401, code: 'bad_login' });
  expect(onUnauthorized).toBe(before);
});

test('a write comes back in a pull', async () => {
  const id = newId();
  const reply = await api.writeRecords([exercise(id, 'Front squat')]);
  expect(reply.records).toHaveLength(1);
  const page = await api.changes(0, 500);
  expect(page.db_id).toBe(reply.db_id);
  expect(page.more).toBe(false);
  expect(page.records.find((record) => record.id === id)).toEqual(reply.records[0]);
  await expect(api.changes(page.next)).resolves.toMatchObject({ records: [], more: false });
});

test('a stale write is 409 and stores nothing', async () => {
  const id = newId();
  await api.writeRecords([exercise(id, 'Hip thrust')]);
  const before = await api.changes(0, 500);
  const error = await rejection(api.writeRecords([exercise(newId(), 'Lunge'), exercise(id, 'Glute bridge', 0)]));
  expect(error).toMatchObject({ status: 409, code: 'stale', index: 1 });
  await expect(api.changes(0, 500)).resolves.toEqual(before);
});

test('a pairing code is six digits and expires in ten minutes', async () => {
  const { code, expires_at_ms } = await api.issuePairingCode();
  // Not `toMatch`: a failure would print the code.
  expect(/^\d{6}$/.test(code)).toBe(true);
  expect(Math.abs(expires_at_ms - Date.now() - 600_000)).toBeLessThanOrEqual(5_000);
});

test('a pairing code dies with its session, and a paired device is listed and revoked', async () => {
  const pair = (code: string) =>
    fetch(`${BASE_URL}/api/v1/pair`, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ code, name: 'test board' }),
    });
  const other = newClient();
  await other.login(OWNER);
  const ended = await other.issuePairingCode();
  await other.logout();
  const refused = await pair(ended.code);
  expect([refused.status, ((await refused.json()) as { error: string }).error]).toEqual([401, 'bad_code']);
  const before = onUnauthorized;
  await expect(other.me()).rejects.toMatchObject({ code: 'unauthorized' });
  expect(onUnauthorized).toBe(before + 1);

  const live = await api.issuePairingCode();
  expect((await pair(live.code)).status).toBe(201);
  const [device] = await api.devices();
  expect(device).toMatchObject({ name: 'test board', revoked: false });
  await api.revokeDevice(device!.id);
  await expect(api.devices()).resolves.toMatchObject([{ revoked: true }]);
});

test('password change and account removal', async () => {
  await api.createAccount({ username: 'guest', password: 'secret1' });
  await expect(api.accounts()).resolves.toEqual(['guest', 'owner']);
  await api.changePassword({ current_password: 'secret1', new_password: 'secret2' });
  await expect(newClient().login(OWNER)).rejects.toMatchObject({ code: 'bad_login' });
  await expect(newClient().login({ ...OWNER, password: 'secret2' })).resolves.toEqual({ username: 'owner', expires_at_ms: expect.any(Number) });
  await expect(api.removeAccount('owner')).rejects.toMatchObject({ status: 409, code: 'cannot_remove_self' });
  await api.removeAccount('guest');
  await expect(api.accounts()).resolves.toEqual(['owner']);
});

test('one year of training days has 52 weeks', async () => {
  const reply = await api.trainingDays(TODAY);
  expect(reply.range).toBe('1y');
  expect(reply.weeks).toHaveLength(52);
});

test('the other stats routes answer for a logged set', async () => {
  const exerciseId = newId();
  const sessionId = newId();
  const logged_at_ms = Date.parse('2026-12-24T10:00:00Z');
  const row = (id: string, kind: string, data: Record<string, unknown>): WebWrite => ({
    id,
    kind,
    hidden: false,
    data,
    base_change_no: 0,
  });
  await api.writeRecords([
    exercise(exerciseId, 'Zercher squat'),
    row(sessionId, 'session', { routine_id: null, variant: null, started_at_ms: logged_at_ms, day: '2026-12-24' }),
    row(newId(), 'set', { session_id: sessionId, exercise_id: exerciseId, set_no: 1, weight_g: 40_000, reps: 5, logged_at_ms }),
  ]);
  const muscles = await api.muscleGroups(TODAY);
  expect(muscles.weeks.at(-1)?.groups.quads).toEqual({ main: 1, helping: 0, volume_g: 200_000 });
  const list = await api.exerciseList(TODAY);
  expect(list.exercises.find((entry) => entry.exercise_id === exerciseId)).toMatchObject({
    sessions: 1,
    last: { day: '2026-12-24', weight_g: 40_000, reps: 5 },
  });
  const series = await api.exerciseSeries(exerciseId, TODAY);
  expect(series.bucket).toBe('session');
  expect(series.points).toEqual([
    { day: '2026-12-24', weight_g: 40_000, reps: 5, volume_g: 200_000, best: false, session_id: sessionId },
  ]);
  await expect(api.exerciseSeries(newId(), TODAY)).rejects.toMatchObject({ status: 404, code: 'not_found' });
});

test("the stats worked out from the replica are the server's own (F04)", async () => {
  const dumbbellId = newId();
  const squatId = newId();
  const row = (id: string, kind: string, data: Record<string, unknown>, hidden = false): WebWrite => ({
    id,
    kind,
    hidden,
    data,
    base_change_no: 0,
  });
  const writes: WebWrite[] = [
    row(dumbbellId, 'exercise', { name: 'Arnold press', primary: 'shoulders', secondary: ['triceps', 'traps'], equipment: 'dumbbell' }),
    exercise(squatId, 'Box squat'),
  ];
  // Sessions over five months, some days with two, one set hidden, one session hidden.
  for (let week = 0; week < 22; week += 1) {
    const day = new Date(Date.parse('2026-07-20T00:00:00Z') + week * 7 * 86_400_000 + (week % 3) * 86_400_000);
    const dayText = day.toISOString().slice(0, 10);
    const sessionId = newId();
    writes.push(row(sessionId, 'session', { routine_id: null, variant: null, started_at_ms: day.getTime(), day: dayText }, week === 5));
    for (let n = 0; n < 3; n += 1) {
      const logged_at_ms = day.getTime() + 36_000_000 + n * 60_000;
      const set = (exerciseId: string, weight_g: number, reps: number, hidden = false) =>
        row(newId(), 'set', { session_id: sessionId, exercise_id: exerciseId, set_no: n + 1, weight_g, reps, logged_at_ms }, hidden);
      writes.push(set(squatId, 60_000 + ((week * 7 + n * 3) % 11) * 2_500, 5 + n));
      if (week % 2 === 0) writes.push(set(dumbbellId, 12_500 + (week % 5) * 1_250, 8, n === 2 && week === 4));
    }
  }
  // At most 100 records a batch.
  for (let at = 0; at < writes.length; at += 100) await api.writeRecords(writes.slice(at, at + 100));
  const records = [];
  for (let since = 0; ; ) {
    const page = await api.changes(since, 500);
    records.push(...page.records);
    if (!page.more) break;
    since = page.next;
  }
  const snapshot = buildSnapshot(records);
  for (const range of ['4w', '12w', '6m', '1y', 'all'] as const) {
    const query = { range, today: '2026-12-30' };
    expect(localTrainingDays(snapshot, query), `training days ${range}`).toEqual(await api.trainingDays(query));
    expect(localMuscleGroups(snapshot, query), `muscle groups ${range}`).toEqual(await api.muscleGroups(query));
    const list = await api.exerciseList(query);
    expect(localExerciseList(snapshot, query), `exercise list ${range}`).toEqual(list);
    for (const entry of list.exercises) {
      const series = await api.exerciseSeries(entry.exercise_id, query);
      expect(localExerciseSeries(snapshot, entry.exercise_id, query), `${entry.name} ${range}`).toEqual(series);
    }
  }
});
