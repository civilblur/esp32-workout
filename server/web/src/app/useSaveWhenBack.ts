/**
 * An editor's SAVE that found the server gone (F08): the draft stays, the page says it will save when back online, and
 * this saves it once the server answers again (the replica's next answered exchange, or the browser online again).
 * Edits go to the server first (GLOSSARY "Replica"), so they wait in the page, not in the web outbox: there they would
 * be written over a record changed meanwhile, and a conflict would go unseen.
 */
import { useEffect, useLayoutEffect, useRef } from 'react';

import { ApiError } from '../api/client';
import { useReplica } from '../model/ReplicaProvider';

/** The save failed because the server did not answer (not a refusal, nor a server error). */
export const isOfflineError = (error: unknown): boolean => error instanceof ApiError && error.code === 'offline';

/** While `waiting`, calls `save` once the server answers again. */
export function useSaveWhenBack(waiting: boolean, save: () => void): void {
  const replica = useReplica();
  const latest = useRef(save);
  useLayoutEffect(() => {
    latest.current = save;
  });
  useEffect(() => {
    if (!waiting) return;
    const tryAgain = () => {
      if (!replica.offline()) latest.current();
    };
    const stop = replica.subscribeExchanges(tryAgain);
    window.addEventListener('online', tryAgain);
    return () => {
      stop();
      window.removeEventListener('online', tryAgain);
    };
  }, [waiting, replica]);
}
