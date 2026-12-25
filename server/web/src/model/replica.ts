/**
 * The web app's in-memory copy of every record (GLOSSARY "Replica"), pulled with `/changes`. Pages read snapshots of
 * it; an edit goes to the server first and the replica takes the stored version.
 */
import { ApiError, type ApiClient } from '../api/client';
import type { PulledRecord, WebWrite } from '../api/types';
import {
  defaultSettings,
  parseRecord,
  SEED_ROTATION_ID,
  SEED_SETTINGS_ID,
  type Exercise,
  type Handle,
  type LoggedSet,
  type Parsed,
  type Rotation,
  type Routine,
  type Session,
  type TrainingSettings,
  type WeightPlate,
} from './records';

/** Every record by kind, hidden ones included. Never changed in place: a change makes a new one. */
export interface Snapshot {
  exercises: Exercise[];
  routines: Routine[];
  rotation: Rotation | null;
  settings: TrainingSettings;
  sessions: Session[];
  sets: LoggedSet[];
  plates: WeightPlate[];
  handles: Handle[];
}

/** A save refused because a record changed since it was read. The replica is refreshed by then. */
export class StaleError extends Error {
  constructor(
    /** The record of the batch, from 0. */
    readonly index: number,
  ) {
    super('stale');
    this.name = 'StaleError';
  }
}

const PAGE = 500;

type Value<K extends Parsed['kind']> = Extract<Parsed, { kind: K }>['value'];

/** Of the records there is one of: the latest visible one, as the server picks the settings. */
function latest<T extends Rotation | TrainingSettings>(all: T[]): T | undefined {
  return all.filter((v) => !v.hidden).sort((a, b) => a.changedAtMs - b.changedAtMs || a.changeNo - b.changeNo).at(-1);
}

function byName<T extends { name: string; id: string }>(all: T[]): T[] {
  return all.sort((a, b) => a.name.localeCompare(b.name, 'en') || a.id.localeCompare(b.id));
}

/** The settings when no visible record holds them: the defaults, written over the seed's record. */
function fallbackSettings(held: TrainingSettings | undefined): TrainingSettings {
  return {
    id: SEED_SETTINGS_ID,
    changeNo: 0,
    changedAtMs: 0,
    extra: {},
    raw: {},
    ...held,
    ...defaultSettings,
    hidden: false,
  };
}

/** The rotation when its only record is hidden: an empty one, written over that record from its base. */
function fallbackRotation(held: Rotation | undefined): Rotation | null {
  return held === undefined ? null : { ...held, routineIds: [], hidden: false };
}

export function buildSnapshot(records: Iterable<PulledRecord>): Snapshot {
  const parsed = Array.from(records, parseRecord);
  const of = <K extends Parsed['kind']>(kind: K): Value<K>[] =>
    parsed.flatMap((p) => (p?.kind === kind ? [p.value as Value<K>] : []));
  const settings = of('settings');
  const rotations = of('rotation');
  return {
    exercises: byName(of('exercise')),
    routines: byName(of('routine')),
    rotation: latest(rotations) ?? fallbackRotation(rotations.find((r) => r.id === SEED_ROTATION_ID)),
    settings: latest(settings) ?? fallbackSettings(settings.find((s) => s.id === SEED_SETTINGS_ID)),
    sessions: of('session'),
    sets: of('set'),
    plates: of('weight_chip'),
    handles: of('handle'),
  };
}

export class Replica {
  private records = new Map<string, PulledRecord>();
  private cursor = 0;
  private dbId: string | null = null;
  private cache: Snapshot | null = null;
  private readonly listeners = new Set<() => void>();
  private queue: Promise<unknown> = Promise.resolve();
  private unanswered = false;
  private failedLoad = false;
  private readonly exchangeListeners = new Set<() => void>();
  /** Counts the clears: what was asked for before the last one no longer lands. */
  private epoch = 0;

  constructor(private readonly api: ApiClient) {}

  /** Every record from the start. What was held stays until the last page is in. */
  load(): Promise<void> {
    const at = this.epoch;
    return this.inTurn(at, () => this.pullAll(at));
  }

  /** What changed since the last pull. */
  refresh(): Promise<void> {
    const at = this.epoch;
    return this.inTurn(at, () => this.pullNew(at));
  }

  /** Forgets every record, at the end of a session. The next load or refresh pulls from the start. */
  clear(): void {
    this.epoch += 1;
    this.records = new Map();
    this.cursor = 0;
    this.dbId = null;
    this.unanswered = false;
    this.failedLoad = false;
    this.changed();
  }

  /** Writes to the server and takes the stored versions. Throws `StaleError` when a record changed meanwhile. */
  save(writes: WebWrite[]): Promise<PulledRecord[]> {
    const at = this.epoch;
    return this.inTurn(at, async () => {
      let reply;
      try {
        reply = await this.api.writeRecords(writes);
      } catch (error) {
        if (!(error instanceof ApiError && error.status === 409 && error.code === 'stale')) throw error;
        // Offline by now: the next refresh brings it.
        await this.pullNew(at).catch(() => {});
        throw new StaleError(error.index ?? 0);
      }
      if (at !== this.epoch) return reply.records;
      if (this.dbId !== null && reply.db_id !== this.dbId) {
        // The write is stored: a failed reload must not look like a failed save.
        await this.pullAll(at).catch(() => {});
      } else if (this.apply(this.records, reply.records)) {
        this.changed();
      }
      return reply.records;
    });
  }

  snapshot(): Snapshot {
    this.cache ??= buildSnapshot(this.records.values());
    return this.cache;
  }

  subscribe(listener: () => void): () => void {
    this.listeners.add(listener);
    return () => {
      this.listeners.delete(listener);
    };
  }

  /** The server did not answer the last load, refresh or save, or failed it (5xx). */
  offline(): boolean {
    return this.unanswered;
  }

  /** A pull has succeeded: until then an empty snapshot says nothing about the database. */
  loaded(): boolean {
    return this.dbId !== null;
  }

  /** Nothing is loaded yet, and the last try failed. */
  loadError(): boolean {
    return this.failedLoad;
  }

  /** Told after every load, refresh and save, whether it changed a record or not. */
  subscribeExchanges(listener: () => void): () => void {
    this.exchangeListeners.add(listener);
    return () => {
      this.exchangeListeners.delete(listener);
    };
  }

  /** One exchange with the server at a time, so an older answer never lands on a newer one. */
  private inTurn<T>(at: number, task: () => Promise<T>): Promise<T> {
    const result = this.queue.then(task).then(
      (value) => {
        this.exchanged(at);
        return value;
      },
      (error: unknown) => {
        this.exchanged(at, { error });
        throw error;
      },
    );
    this.queue = result.catch(() => {});
    return result;
  }

  private exchanged(at: number, failure?: { error: unknown }): void {
    // One begun before `clear` says nothing about what is held now.
    if (at === this.epoch) {
      const error = failure?.error;
      this.unanswered = error instanceof ApiError && (error.code === 'offline' || error.status >= 500);
      this.failedLoad = failure !== undefined && !this.loaded();
    }
    // On their own turn: one that throws must not fail the exchange it is told of.
    for (const listener of this.exchangeListeners) queueMicrotask(listener);
  }

  private async pullAll(at: number): Promise<void> {
    while (at === this.epoch) {
      const records = new Map<string, PulledRecord>();
      let page = await this.api.changes(0, PAGE);
      const dbId = page.db_id;
      this.apply(records, page.records);
      while (at === this.epoch && page.more && page.db_id === dbId) {
        page = await this.api.changes(page.next, PAGE);
        this.apply(records, page.records);
      }
      if (at !== this.epoch) return;
      // A backup restored between two pages: start over.
      if (page.db_id !== dbId) continue;
      this.records = records;
      this.cursor = page.next;
      this.dbId = dbId;
      this.changed();
      return;
    }
  }

  private async pullNew(at: number): Promise<void> {
    if (at !== this.epoch) return;
    if (this.dbId === null) return this.pullAll(at);
    let more = true;
    while (more) {
      const page = await this.api.changes(this.cursor, PAGE);
      if (at !== this.epoch) return;
      // Another database (a restored backup): nothing held counts any more.
      if (page.db_id !== this.dbId) return this.pullAll(at);
      this.cursor = page.next;
      if (this.apply(this.records, page.records)) this.changed();
      more = page.more;
    }
  }

  /** Takes each record that is newer than the held one; true when one was. */
  private apply(into: Map<string, PulledRecord>, records: PulledRecord[]): boolean {
    let took = false;
    for (const record of records) {
      const held = into.get(record.id);
      if (held !== undefined && held.change_no >= record.change_no) continue;
      into.set(record.id, record);
      took = true;
    }
    return took;
  }

  private changed(): void {
    this.cache = null;
    for (const listener of this.listeners) listener();
  }
}
