/** A snapshot for model and page tests: the seed records, with any part replaced. */
import seed from '../../../protocol/seed.json';
import type { PulledRecord } from '../src/api/types';
import { buildSnapshot, type Snapshot } from '../src/model/replica';

/** The seed as the server's `/changes` gives it. */
export const seedRecords: PulledRecord[] = (seed.records as Omit<PulledRecord, 'change_no'>[]).map(
  (record, index) => ({ ...record, change_no: index + 1 }),
);

export function snapshotOf(partial: Partial<Snapshot> = {}): Snapshot {
  return { ...buildSnapshot(seedRecords), ...partial };
}
