/** The running session (GLOSSARY) as the pill and the dashboard's bar show it, by the server's time. */
import { useEffect, useState } from 'react';

import type { Routine } from '../model/records';
import { useShownLiveState, useSnapshot } from '../model/ReplicaProvider';
import { serverNow } from '../model/serverClock';
import { sessionRows } from '../model/session';
import { variantName } from '../model/suggestion';
import { runningOf } from '../model/shownLive';
import type { RunningSession } from '../model/summary';

/** Redraws when the running session stops (its newest set turns the session gap old), without waiting for a pull. */
export function useRedrawAt(atMs: number | undefined): void {
  // Counted up by the timer, which is then set again while the end has not come: the server's offset moves with each
  // exchange, and a timer can fire a little early.
  const [fired, redraw] = useState(0);
  useEffect(() => {
    if (atMs === undefined) return;
    // A longer delay than a timer holds would fire at once, and again each time it is set anew.
    const wait = Math.min(Math.max(0, atMs - serverNow()), 2 ** 31 - 1);
    const timer = setTimeout(() => redraw((n) => n + 1), wait);
    return () => clearTimeout(timer);
  }, [atMs, fired]);
}

export interface ShownSession extends RunningSession {
  /** Its routine's record, a deleted one's too; `null` when the records hold none. */
  record: Routine | null;
  /** The routine, unless deleted. */
  routine: Routine | null;
  /** `B1`; empty without a variant or a record. */
  variant: string;
  /** The session page has an exercise to show for it: without one there is nothing to open. */
  open: boolean;
}

export function useRunningSession(): ShownSession | null {
  const snapshot = useSnapshot();
  // The shown live state's session: the server's while the stream is open (spec "Devices").
  const running = runningOf(useShownLiveState().session, snapshot);
  useRedrawAt(running?.endsAtMs);
  if (!running) return null;
  const record = snapshot.routines.find((r) => r.id === running.routineId) ?? null;
  const routine = record && !record.hidden ? record : null;
  return {
    ...running,
    record,
    routine,
    variant: record ? variantName(record, running.variantIndex) : '',
    open: sessionRows(snapshot, routine, running.variantIndex, running.sessionId).length > 0,
  };
}
