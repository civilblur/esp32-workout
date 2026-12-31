/**
 * What the session page shows of the snapshot and what its controls write (spec "The session page"): the routine of
 * the address, or the running session; its exercises, the selected one and the form; LOG SET, UNDO and the variant,
 * through the web outbox. Every time is the server's (`serverNow`).
 */
import { useEffect, useLayoutEffect, useRef, useState } from 'react';

import { newId } from '../../../model/ids';
import type { NewPendingWrite } from '../../../model/localStore';
import type { LoggedSet, RestAlarm, RestAlarmStop, Routine } from '../../../model/records';
import { useOutbox, useOutboxState, useShownLiveState, useSnapshot } from '../../../model/ReplicaProvider';
import { serverNow } from '../../../model/serverClock';
import {
  findSelected,
  lastSetOf,
  LOG_HOLD_MS,
  planLogSet,
  prefill,
  REST_STEP_MS,
  sessionRows,
  sessionToJoin,
  type SessionRow,
} from '../../../model/session';
import { nextVariant, variantName } from '../../../model/suggestion';
import { runningOf } from '../../../model/shownLive';
import { runningSession, type RunningSession } from '../../../model/summary';
import { hrefOf, redirect, type Route } from '../../router';
import { useRedrawAt } from '../../useRunningSession';

export type SessionRoute = Extract<Route, { name: 'session' }>;

export interface SessionForm {
  weightG: number;
  reps: number;
}

/** The rest after the session's last counted set, shown or not by now (`restView`). */
export interface SessionRest {
  setId: string;
  endMs: number;
  totalMs: number;
}

export interface SessionModel {
  /**
   * The web outbox's waiting writes are in the snapshot: until then a session logged here and not yet confirmed (with
   * no signal, before a reload) would not be seen running. Nothing is shown, decided or written before.
   */
  ready: boolean;
  /** Nothing to show: no running session at `/session`, or no such routine. The page goes to the dashboard. */
  gone: boolean;
  /** The routine shown; `null` when the running session's routine is gone (deleted, or not pulled yet). */
  routine: Routine | null;
  /** The routine's name, a deleted one's too; `null` when the records hold none (not pulled yet). */
  title: string | null;
  /** The running session shown; `null` until the first LOG SET makes one. */
  session: RunningSession | null;
  /** From 0; -1 without variants. */
  variantIndex: number;
  /** The variants to switch between (`B1`, `B2`); none without a routine or without variants. */
  variantNames: string[];
  rows: SessionRow[];
  /** The selected row; -1 with no rows. */
  selected: number;
  /** What LOG SET logs for the selected row: what was typed for it, else its prefill. */
  form: SessionForm | null;
  /** The number of the set LOG SET logs. */
  setNumber: number;
  /** The selected exercise's last visible set in the session: what UNDO hides. */
  lastSet: LoggedSet | null;
  /** LOG SET would log now: not within `LOG_HOLD_MS` of a set, nor while a set is on its way to the store. */
  canLog: boolean;
  /** `null` without a running session or a set in it. */
  rest: SessionRest | null;
  /** The rest alarm picked in Settings. */
  restAlarm: RestAlarm;
  /** How long it rings (GLOSSARY "Alarm stops after"). */
  restAlarmStopS: RestAlarmStop;
  logSet(): void;
  /** `+1 MIN`: the rest ends a minute later. */
  addRestMinute(): void;
  undo(): void;
  setVariant(index: number): void;
  select(index: number): void;
  /** Keeps the selected row selected, as a tap would, until the returned function puts the choice back. */
  pin(): () => void;
  setWeight(weightG: number): void;
  setReps(reps: number): void;
}

export function useSessionModel(route: SessionRoute): SessionModel {
  const snapshot = useSnapshot();
  const outbox = useOutbox();
  const { ready } = useOutboxState();
  // The shown live state (spec "Devices"): the server's while the stream is open, with this page's taps on top.
  const shown = useShownLiveState().session;
  const running = runningOf(shown, snapshot);
  useRedrawAt(running?.endsAtMs);

  const [tappedId, setTappedId] = useState<string | null>(null);
  /** The row was kept by an UNDO, not a tap: once its sets are done again the page moves on (F10). */
  const [keptByUndo, setKeptByUndo] = useState(false);
  /** Typed on the form, by exercise; kept while the page is open. */
  const [typed, setTyped] = useState<ReadonlyMap<string, SessionForm>>(new Map());
  // The refs answer a second tap before React has drawn the first; the states draw LOG SET's availability.
  const writing = useRef(false);
  const holding = useRef(false);
  const holdTimer = useRef<ReturnType<typeof setTimeout> | undefined>(undefined);
  const [busy, setBusy] = useState(false);
  const [held, setHeld] = useState(false);
  useEffect(() => () => clearTimeout(holdTimer.current), []);
  /** The ids this page enqueued: its own sets keep its own rule. */
  const enqueued = useRef(new Set<string>());
  /** The shown last set as last seen; `undefined` until the first render with `ready`, which seeds it. */
  const lastSeen = useRef<{ atMs: number; id: string } | null | undefined>(undefined);
  /** A layer holds the selected row (`pin`): a set logged elsewhere does not move it meanwhile. */
  const pinned = useRef(false);

  const record = (id: string | null) => snapshot.routines.find((r) => r.id === id);
  const visible = (id: string | null) => {
    const found = record(id);
    return found && !found.hidden ? found : null;
  };
  // The address's routine is the running session when the routines match; the session then keeps its own variant.
  const session = running && (route.routineId === null || route.routineId === running.routineId) ? running : null;
  const routine = session ? visible(session.routineId) : visible(route.routineId);
  const variantCount = routine?.variants.length ?? 0;
  const asked = route.variant !== null && route.variant <= variantCount ? route.variant - 1 : null;
  const variantIndex = session ? session.variantIndex : routine ? (asked ?? nextVariant(snapshot, routine)) : -1;
  // The session with its twins (L1): their sets count as its own.
  const group = session ? (shown?.id === session.sessionId ? [shown.id, ...shown.twins] : session.sessionId) : null;
  const rows = session || routine ? sessionRows(snapshot, routine, variantIndex, group) : [];
  const gone = ready && rows.length === 0;

  useLayoutEffect(() => {
    if (gone) redirect(hrefOf({ name: 'dashboard' }));
  }, [gone]);

  const at = rows.length === 0 ? -1 : findSelected(rows, tappedId);
  const row = rows[at];
  const setNumber = row ? row.done + 1 : 1;
  const form = row ? (typed.get(row.exercise.id) ?? prefill(snapshot, row, group, setNumber)) : null;
  const lastSet = row && group !== null ? lastSetOf(snapshot, group, row.exercise.id) : null;
  const title = (session ? record(session.routineId) : record(route.routineId))?.name ?? null;

  // The shown session's rest, when the page shows that session.
  const rest: SessionRest | null =
    session && shown?.rest ? { setId: shown.rest.setId, endMs: shown.rest.endsAtMs, totalMs: shown.rest.totalMs } : null;

  // Spec "Following what was done on another device": a later set logged elsewhere (the board, another browser, another
  // tab) moves the selection to the shown next exercise. The first load, a reload, an undo and this page's own sets
  // move nothing; what was typed stays with its exercise.
  const shownLastId = shown?.lastSet.id ?? null;
  const shownLastAtMs = shown?.lastSet.loggedAtMs ?? 0;
  const shownNext = shown?.next?.exerciseId ?? null;
  const followed = session !== null && shown?.id === session.sessionId;
  useEffect(() => {
    if (!ready) return;
    const seen = lastSeen.current;
    const last = shownLastId === null ? null : { atMs: shownLastAtMs, id: shownLastId };
    if (seen === undefined) {
      lastSeen.current = last;
      return;
    }
    if (last === null || (seen !== null && (last.atMs < seen.atMs || (last.atMs === seen.atMs && last.id <= seen.id)))) {
      return;
    }
    lastSeen.current = last;
    if (enqueued.current.has(last.id) || !followed || shownNext === null || pinned.current) return;
    setTappedId(shownNext);
    setKeptByUndo(false);
  }, [ready, shownLastId, shownLastAtMs, shownNext, followed]);

  const type = (change: Partial<SessionForm>) => {
    if (!row || !form) return;
    setTyped((all) => new Map(all).set(row.exercise.id, { ...form, ...change }));
  };

  // A write the store refuses shows nothing as logged and keeps the form as it was; the console says why.
  const write = (writes: NewPendingWrite[], then: () => void = () => {}) => {
    for (const each of writes) enqueued.current.add(each.id);
    writing.current = true;
    setBusy(true);
    outbox
      .enqueue(writes)
      .then(then, (error: unknown) => console.warn('session page: not stored:', error))
      .finally(() => {
        writing.current = false;
        setBusy(false);
      });
  };

  const logSet = () => {
    if (!ready || !row || !form || writing.current || holding.current) return;
    // To join the running session the routine must be its own, a deleted one's included.
    const routineId = session ? session.routineId : (routine?.id ?? null);
    // L1: the shown session when it is this routine's (the canonical one, which the page may not have pulled), else
    // this routine's own running session, else a new one.
    const own = runningSession(snapshot, serverNow());
    const joinSessionId = sessionToJoin(shown, own && own.routineId === routineId ? own.sessionId : null, routineId);
    const request = {
      routineId,
      variantIndex,
      exerciseId: row.exercise.id,
      weightG: form.weightG,
      reps: form.reps,
      joinSessionId,
      // Only the shown session's twins count with it; a routine's own running session has none here.
      twins: shown && joinSessionId === shown.id ? shown.twins : [],
    };
    const planned = planLogSet(snapshot, request, serverNow());
    // This set ends the row again after an UNDO: on to the next exercise with sets left, as after any last set. Let go
    // now, not once it is stored: the row must not show as selected past its plan in between.
    if (keptByUndo && row.exercise.id === tappedId && row.done + 1 >= row.sets) {
      setTappedId(null);
      setKeptByUndo(false);
    }
    write([...(planned.session ? [planned.session] : []), planned.set], () => {
      holding.current = true;
      setHeld(true);
      holdTimer.current = setTimeout(() => {
        holding.current = false;
        setHeld(false);
      }, LOG_HOLD_MS);
    });
  };

  const addRestMinute = () => {
    if (!ready || !session || !rest || writing.current) return;
    // GLOSSARY "Rest change": its own record, so every tap on every device counts, two at once too.
    const patch = { session_id: session.sessionId, set_id: rest.setId, add_ms: REST_STEP_MS };
    write([{ id: newId(), kind: 'rest_change', patch }]);
  };

  const undo = () => {
    if (!ready || !row || !lastSet || writing.current) return;
    const exerciseId = row.exercise.id;
    write([{ id: lastSet.id, kind: 'set', patch: {}, hidden: true }], () => {
      // The row stays selected for the set that takes the undone one's place.
      setTappedId(exerciseId);
      setKeptByUndo(true);
    });
  };

  const setVariant = (index: number) => {
    if (!ready || index === variantIndex) return;
    if (session) {
      if (!writing.current) write([{ id: session.sessionId, kind: 'session', patch: { variant: index + 1 } }]);
    } else if (routine) {
      // Before the first set the address holds the choice, so a reload keeps it.
      redirect(hrefOf({ name: 'session', routineId: routine.id, variant: index + 1 }));
    }
  };

  return {
    ready,
    gone,
    routine,
    title,
    session,
    variantIndex,
    variantNames: routine ? routine.variants.map((_, index) => variantName(routine, index)) : [],
    rows,
    selected: at,
    form,
    setNumber,
    lastSet,
    canLog: ready && row !== undefined && !busy && !held,
    rest,
    restAlarm: snapshot.settings.restAlarm,
    restAlarmStopS: snapshot.settings.restAlarmStopS,
    logSet,
    addRestMinute,
    undo,
    setVariant,
    select: (index) => {
      setTappedId(rows[index]?.exercise.id ?? null);
      setKeptByUndo(false);
    },
    pin: () => {
      setTappedId(row?.exercise.id ?? null);
      pinned.current = true;
      return () => {
        pinned.current = false;
        setTappedId(tappedId);
      };
    },
    setWeight: (weightG) => type({ weightG }),
    setReps: (reps) => type({ reps }),
  };
}
