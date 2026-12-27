/** Gives the pages the replica and the web outbox, and keeps both going while the app is open (W7, WS9). */
import {
  createContext,
  useCallback,
  useContext,
  useEffect,
  useState,
  useSyncExternalStore,
  type Dispatch,
  type ReactNode,
  type SetStateAction,
} from 'react';

import { openChangesStream } from '../api/stream';
import { Outbox, type OutboxState } from './outbox';
import type { Replica, Snapshot } from './replica';

const REFRESH_MS = 60_000;
/** While a session page is shown and the changes stream is down, so a set logged on the board shows within it (WS16). */
export const QUICK_REFRESH_MS = 15_000;

const ReplicaContext = createContext<Replica | null>(null);
const OutboxContext = createContext<Outbox | null>(null);
/** Counts the pages shown that want the quick refresh. */
const QuickContext = createContext<Dispatch<SetStateAction<number>> | null>(null);

/** The tab's outbox: one per replica, kept from one login to the next, as the replica is. */
const outboxes = new WeakMap<Replica, Outbox>();

function outboxOf(replica: Replica): Outbox {
  let outbox = outboxes.get(replica);
  if (outbox === undefined) {
    outbox = new Outbox({ store: replica.store, api: replica.api, replica });
    outboxes.set(replica, outbox);
  }
  return outbox;
}

/**
 * Keeps the changes stream open and pulls when it names a change not yet held. One pull at a time: what comes during
 * one asks for one more at most. Returns the way to close it.
 */
function followChanges(replica: Replica, onLive: (live: boolean) => void): () => void {
  let pulling = false;
  /** The newest `change_no` named during the pull under way. */
  let named = 0;
  const pull = () => {
    pulling = true;
    named = 0;
    replica.refresh().then(
      () => {
        pulling = false;
        if (named > replica.getCursor()) pull();
      },
      // Left to the next message or refresh.
      () => {
        pulling = false;
      },
    );
  };
  return openChangesStream(
    ({ changeNo }) => {
      if (changeNo <= replica.getCursor()) return;
      if (pulling) named = Math.max(named, changeNo);
      else pull();
    },
    // The refresh is answered 401, which the API client reports: the app goes to the login.
    { onLive, onSessionEnded: () => void replica.refresh().catch(() => {}) },
  );
}

export function ReplicaProvider({ replica, children }: { replica: Replica; children: ReactNode }) {
  const outbox = outboxOf(replica);
  const [quick, setQuick] = useState(0);
  /** The changes stream is open. */
  const [live, setLive] = useState(false);
  const fast = quick > 0 && !live;

  // The provider is there only while logged in, and so is the stream.
  useEffect(() => {
    const close = followChanges(replica, setLive);
    return () => {
      close();
      setLive(false);
    };
  }, [replica]);

  useEffect(() => {
    // A failed one is left to the next; a lost session is the API client's to report.
    const refresh = () => void replica.refresh().catch(() => {});
    const flush = () => void outbox.flush();
    const onVisibility = () => {
      if (document.visibilityState !== 'visible') return;
      refresh();
      flush();
    };
    // After a refresh the server answered (a RETRY too). Not after the outbox's own exchanges, nor once the session is
    // over: a cleared replica holds nothing.
    const stopExchanges = replica.subscribeExchanges(() => {
      if (replica.loaded() && !replica.offline() && !outbox.state().sending) flush();
    });
    document.addEventListener('visibilitychange', onVisibility);
    window.addEventListener('online', flush);
    // The app has just opened: after a login, or a reload.
    flush();
    return () => {
      stopExchanges();
      document.removeEventListener('visibilitychange', onVisibility);
      window.removeEventListener('online', flush);
      // Closed for a login: its flush sends what waits.
      outbox.pause();
    };
  }, [replica, outbox]);

  // Every minute. While a page asks for it and the stream is down: every 15 s instead, only while the tab is visible
  // (its return refreshes).
  useEffect(() => {
    const refresh = () => void replica.refresh().catch(() => {});
    const timer = fast
      ? window.setInterval(() => {
          if (document.visibilityState === 'visible') refresh();
        }, QUICK_REFRESH_MS)
      : window.setInterval(refresh, REFRESH_MS);
    return () => window.clearInterval(timer);
  }, [replica, fast]);

  return (
    <ReplicaContext.Provider value={replica}>
      <OutboxContext.Provider value={outbox}>
        <QuickContext.Provider value={setQuick}>{children}</QuickContext.Provider>
      </OutboxContext.Provider>
    </ReplicaContext.Provider>
  );
}

export function useReplica(): Replica {
  const replica = useContext(ReplicaContext);
  if (replica === null) throw new Error('no ReplicaProvider above');
  return replica;
}

/** While the calling page is shown and the stream is down, a visible tab refreshes the replica every 15 s (WS16). */
export function useQuickRefresh(): void {
  const setQuick = useContext(QuickContext);
  if (setQuick === null) throw new Error('no ReplicaProvider above');
  useEffect(() => {
    setQuick((n) => n + 1);
    return () => setQuick((n) => n - 1);
  }, [setQuick]);
}

export function useSnapshot(): Snapshot {
  const replica = useReplica();
  const subscribe = useCallback((listener: () => void) => replica.subscribe(listener), [replica]);
  return useSyncExternalStore(subscribe, () => replica.snapshot());
}

export function useOutbox(): Outbox {
  const outbox = useContext(OutboxContext);
  if (outbox === null) throw new Error('no ReplicaProvider above');
  return outbox;
}

export function useOutboxState(): OutboxState {
  const outbox = useOutbox();
  const subscribe = useCallback((listener: () => void) => outbox.subscribe(listener), [outbox]);
  return useSyncExternalStore(subscribe, () => outbox.state());
}
