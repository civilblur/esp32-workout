/** A server for page tests, holding the seed: it stores writes, and `change` is another writer's edit. */
import type { ApiClient } from '../src/api/client';
import type { PulledRecord, WebWrite } from '../src/api/types';
import { seedRecords } from './snapshot';

export function fakeServer() {
  const held = new Map(seedRecords.map((r) => [r.id, r]));
  let last = seedRecords.length;
  const put = (record: Omit<PulledRecord, 'change_no'>) => {
    const stored = { ...record, change_no: ++last };
    held.set(record.id, stored);
    return stored;
  };
  const changes: ApiClient['changes'] = (since) =>
    Promise.resolve({
      records: [...held.values()].filter((r) => r.change_no > since).sort((a, b) => a.change_no - b.change_no),
      next: last,
      more: false,
      db_id: 'd'.repeat(32),
    });
  const writeRecords = (writes: WebWrite[]) =>
    Promise.resolve({
      db_id: 'd'.repeat(32),
      records: writes.map(({ id, kind, hidden, data }) =>
        put({ id, kind, hidden, data, changed_at_ms: 1, approx: false, writer: 'web' }),
      ),
    });
  const change = (id: string, data: Record<string, unknown>) => {
    const record = held.get(id)!;
    return put({ ...record, data: { ...record.data, ...data } });
  };
  return { held, changes, writeRecords, change };
}
