/**
 * The shown live state (GLOSSARY "Shown live state"; spec "Devices"): what the session page and the pill show. While
 * the stream is open and has given a `live` message of the replica's database, the server's decision, with this
 * browser's own writes on top that the message does not cover yet; otherwise the page's own decision (`liveStateOf`).
 * The port of the board's `app::ShownLiveState`.
 */
import type { PulledRecord } from '../api/types';
import type { PendingWrite } from './localStore';
import type { LoggedSet, RestChange, Session } from './records';
import type { Snapshot } from './replica';
import { liveStateOf, MAX_ADD_MS, MIN_ADD_MS, type LiveState } from './session';
import { localDay } from './days';
import type { RunningSession } from './summary';

export interface ShownInput {
  /** The replica's records with the outbox's pending writes over them. */
  snapshot: Snapshot;
  /** The last `live` message, `null` before any. */
  live: LiveState | null;
  /** The changes stream is open. */
  open: boolean;
  /** The replica's database. */
  dbId: string | null;
  /** The `change_no` the replica pulled up to (information: SL7 shows the server's state whatever it is). */
  cursor: number;
  /** The newest `change_no` a write of any tab was confirmed at (`Outbox.confirmedSeen`). */
  confirmedChangeNo: number;
  /** The outbox's waiting writes. */
  pending: readonly PendingWrite[];
  /** The version of a record the server sent last (`Replica.heldRecord`); none: every waiting write is uncovered. */
  held?: (id: string) => PulledRecord | undefined;
  /** Server time. */
  nowMs: number;
}

export interface ShownLive {
  session: LiveState['session'];
  /** The server's decision is shown (with own writes on top). */
  online: boolean;
}

/** The held version is the write's result (the server's "repeated write"), stored at or below `covered`. */
function isStoredBy(write: PendingWrite, held: PulledRecord | undefined, covered: number): boolean {
  if (held === undefined || held.change_no <= 0 || held.change_no > covered) return false;
  if (held.kind !== write.kind || (write.hidden ?? held.hidden) !== held.hidden) return false;
  return Object.entries(write.patch).every(
    ([key, value]) => JSON.stringify(held.data[key] ?? null) === JSON.stringify(value ?? null),
  );
}

const clamp = (value: number, low: number, high: number) => Math.min(Math.max(value, low), high);

export function shownLiveState(input: ShownInput): ShownLive {
  const { snapshot, live, nowMs } = input;
  if (!input.open || live === null || input.dbId === null || live.dbId !== input.dbId) {
    return { session: liveStateOf(snapshot, nowMs), online: false };
  }
  const covered = live.changeNo;
  // Own writes the message does not cover: waiting ones, and confirmed ones above its change number (up to the newest
  // confirmed one; what was pulled past that is another device's, and the server decides it).
  // A waiting write the server already stored (sent by another tab, or its reply lost) is covered once the replica holds
  // that version at a change number the message reaches: the change number its reply gives (re-review R1).
  const pendingIds = new Set(
    input.pending.filter((write) => !isStoredBy(write, input.held?.(write.id), covered)).map((write) => write.id),
  );
  const confirmed = input.confirmedChangeNo;
  const isOwn = (record: { id: string; changeNo: number }) =>
    pendingIds.has(record.id) || (record.changeNo > covered && record.changeNo <= confirmed);
  const ownSets = snapshot.sets.filter(isOwn);
  const ownChanges = snapshot.restChanges.filter(isOwn);
  const ownSessions = snapshot.sessions.filter(isOwn);
  const confirmedAbove = confirmed > covered;
  if (ownSets.length + ownChanges.length + ownSessions.length === 0 && !confirmedAbove) {
    return {
      session: live.session !== null && nowMs >= live.session.endsAtMs ? null : live.session,
      online: true,
    };
  }
  return {
    session: predict(snapshot, live.session, ownSets.length > 0, ownChanges, nowMs),
    online: true,
  };
}

/**
 * The page's own decision over its records with the live state's last set (and its session) added where it has not
 * pulled them; the server's rest of that set, plus own rest changes, and its next while no own set moves it.
 */
function predict(
  snapshot: Snapshot,
  live: LiveState['session'],
  hasOwnSet: boolean,
  ownChanges: RestChange[],
  nowMs: number,
): LiveState['session'] {
  if (live === null) return liveStateOf(snapshot, nowMs);
  const sets = [...snapshot.sets];
  const sessions = [...snapshot.sessions];
  if (!sessions.some((each) => each.id === live.id)) sessions.push(standInSession(live));
  if (!sets.some((each) => each.id === live.lastSet.id)) sets.push(standInSet(live));
  const decided = liveStateOf({ ...snapshot, sets, sessions }, nowMs);
  if (decided === null || decided.lastSet.id !== live.lastSet.id) return decided;
  let rest = decided.rest;
  if (live.rest !== null && live.rest.setId === live.lastSet.id) {
    let end = live.rest.endsAtMs;
    for (const change of ownChanges) {
      if (!change.hidden && change.setId === live.lastSet.id) end += clamp(change.addMs, MIN_ADD_MS, MAX_ADD_MS);
    }
    rest = {
      setId: live.lastSet.id,
      endsAtMs: end,
      totalMs: end - live.lastSet.loggedAtMs,
    };
  }
  return { ...decided, rest, next: hasOwnSet ? decided.next : live.next };
}

const standIn = {
  hidden: false,
  changeNo: 0,
  changedAtMs: 0,
  extra: {},
  raw: {},
};

/** The live state's session, for a page that has not pulled it. */
function standInSession(live: NonNullable<LiveState['session']>): Session {
  return {
    ...standIn,
    id: live.id,
    routineId: live.routineId,
    variant: live.variant,
    startedAtMs: live.startedAtMs,
    day: localDay(live.startedAtMs),
    rest: null,
  };
}

/** The live state's last set, for a page that has not pulled it: of the canonical session. */
function standInSet(live: NonNullable<LiveState['session']>): LoggedSet {
  return {
    ...standIn,
    id: live.lastSet.id,
    sessionId: live.id,
    exerciseId: live.lastSet.exerciseId,
    setNo: 0,
    weightG: 0,
    reps: 0,
    loggedAtMs: live.lastSet.loggedAtMs,
    corrects: null,
  };
}

/** The shown session as the pill and the session page read it (`RunningSession`): its group's visible sets counted. */
export function runningOf(shown: LiveState['session'], snapshot: Snapshot): RunningSession | null {
  if (shown === null) return null;
  const group = new Set([shown.id, ...shown.twins]);
  return {
    sessionId: shown.id,
    routineId: shown.routineId,
    variantIndex: shown.variant === null ? -1 : shown.variant - 1,
    setCount: snapshot.sets.filter((set) => !set.hidden && group.has(set.sessionId)).length,
    endsAtMs: shown.endsAtMs,
  };
}
