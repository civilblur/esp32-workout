/** An `ApiClient` for app tests: signed out of nothing, one empty database. Replace the calls a test cares about. */
import type { ApiClient } from '../src/api/client';

/** The session ends long after any test. */
export const session = (username: string) => ({ username, expires_at_ms: Date.now() + 86_400_000 });

export function fakeApi(overrides: Partial<ApiClient> = {}): ApiClient {
  const unused = (name: string) => () => Promise.reject(new Error(`fakeApi: ${name} is not scripted`));
  const calls = {
    health: () => Promise.resolve({ ok: true, name: 'SIBYL SYSTEM OS', version: '0.1.0' }),
    setupStatus: () => Promise.resolve({ needs_setup: false }),
    setup: ({ username }: { username: string }) => Promise.resolve(session(username)),
    login: ({ username }: { username: string }) => Promise.resolve(session(username)),
    logout: () => Promise.resolve(),
    me: () => Promise.resolve(session('alex')),
    devices: () => Promise.resolve([]),
    mcpTokens: () => Promise.resolve([]),
    accounts: () => Promise.resolve(['alex']),
    changes: () => Promise.resolve({ records: [], next: 0, more: false, db_id: 'd'.repeat(32) }),
    trainingDays: () => Promise.resolve({ range: 'all' as const, target: 2, weeks: [] }),
    exerciseList: () => Promise.resolve({ range: '12w' as const, exercises: [] }),
    muscleGroups: () => Promise.resolve({ range: '12w' as const, weeks: [] }),
    writeRecords: unused('writeRecords'),
    ...overrides,
  };
  return Object.fromEntries(Object.entries(calls).map(([name, call]) => [name, vi.fn(call)])) as unknown as ApiClient;
}
