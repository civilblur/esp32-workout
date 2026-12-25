/** Gives the pages the replica, and keeps it fresh while the app is open (W7). */
import { createContext, useCallback, useContext, useEffect, useSyncExternalStore, type ReactNode } from 'react';

import type { Replica, Snapshot } from './replica';

const REFRESH_MS = 60_000;

const Context = createContext<Replica | null>(null);

export function ReplicaProvider({ replica, children }: { replica: Replica; children: ReactNode }) {
  useEffect(() => {
    // A failed one is left to the next; a lost session is the API client's to report.
    const refresh = () => void replica.refresh().catch(() => {});
    const onVisibility = () => {
      if (document.visibilityState === 'visible') refresh();
    };
    document.addEventListener('visibilitychange', onVisibility);
    const timer = window.setInterval(refresh, REFRESH_MS);
    return () => {
      document.removeEventListener('visibilitychange', onVisibility);
      window.clearInterval(timer);
    };
  }, [replica]);

  return <Context.Provider value={replica}>{children}</Context.Provider>;
}

export function useReplica(): Replica {
  const replica = useContext(Context);
  if (replica === null) throw new Error('no ReplicaProvider above');
  return replica;
}

export function useSnapshot(): Snapshot {
  const replica = useReplica();
  const subscribe = useCallback((listener: () => void) => replica.subscribe(listener), [replica]);
  return useSyncExternalStore(subscribe, () => replica.snapshot());
}
