/** Gives the pages the replica and the web outbox, and keeps both going while the app is open (W7, WS9). */
import {
  createContext,
  useCallback,
  useContext,
  useEffect,
  useMemo,
  useRef,
  useState,
  useSyncExternalStore,
  type Dispatch,
  type ReactNode,
  type SetStateAction,
} from 'react';

import { openChangesStream, type ChangesStream, type HaMessage } from '../api/stream';
import type { LiveState } from './session';
import { serverNow } from './serverClock';
import { shownLiveState, type ShownLive } from './shownLive';
import { HaFeed, HaFeedContext } from './haFeed';
import { Outbox, type OutboxState } from './outbox';
import type { Replica, Snapshot } from './replica';

const REFRESH_MS = 60_000;
/**
 * While a session page is shown and the changes stream is down (or a pull has failed since the last good one), so a set
 * logged on the board shows within it (WS16).
 */
export const QUICK_REFRESH_MS = 15_000;
/**
 * While the server does not answer and the tab is visible, it is asked this often, so the offline banner goes within
 * about 2 s of the server's return (F18). Never while the tab is hidden: its return asks at once.
 */
export const OFFLINE_PROBE_MS = 2_000;
/** How long Home Assistant as last heard stays while the stream is down, for one that opens again at once. */
const HA_GRACE_MS = 1000;

const ReplicaContext = createContext<Replica | null>(null);
const OutboxContext = createContext<Outbox | null>(null);
/** The last `live` message and whether the stream is open now. */
const LiveContext = createContext<{ live: LiveState | null; open: boolean }>({ live: null, open: false });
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
 * one asks for one more at most. `refresh` is how it pulls. Returns the way to close it.
 */
function followChanges(
  replica: Replica,
  refresh: () => Promise<void>,
  onLive: (live: boolean) => void,
  onHa: (message: HaMessage) => void,
  onLiveState: (state: LiveState) => void,
): ChangesStream {
  let pulling = false;
  /** The newest `change_no` named during the pull under way. */
  let named = 0;
  const pull = () => {
    pulling = true;
    named = 0;
    refresh().then(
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
    { onLive, onHa, onLiveState, onSessionEnded: () => void refresh().catch(() => {}) },
  );
}

export function ReplicaProvider({ replica, children }: { replica: Replica; children: ReactNode }) {
  const outbox = outboxOf(replica);
  // Home Assistant as the stream says it (web streams only): one per login, as the stream is.
  const [haFeed] = useState(() => new HaFeed());
  const [quick, setQuick] = useState(0);
  /** The changes stream is open. */
  const [live, setLive] = useState(false);
  /** The last `live` message (GLOSSARY "Live session state"). */
  const [liveState, setLiveState] = useState<LiveState | null>(null);
  /**
   * A `live` message that came while an outbox batch was in flight, the latest only. It may already hold a write that
   * the outbox still shows as waiting, which would then count twice: it is shown once that batch's reply is taken.
   */
  const heldLive = useRef<LiveState | null>(null);
  const takeLiveState = useCallback(
    (state: LiveState) => {
      if (outbox.state().sending) heldLive.current = state;
      else setLiveState(state);
    },
    [outbox],
  );
  useEffect(
    () =>
      outbox.subscribe(() => {
        if (outbox.state().sending || heldLive.current === null) return;
        setLiveState(heldLive.current);
        heldLive.current = null;
      }),
    [outbox],
  );
  /** A pull has failed and none has succeeded since: what a message named may be missing. */
  const [behind, setBehind] = useState(false);
  const offline = useSyncExternalStore(
    useCallback((listener: () => void) => replica.subscribeExchanges(listener), [replica]),
    () => replica.offline(),
  );
  const stream = useRef<ChangesStream | null>(null);
  const fast = quick > 0 && (!live || behind);
  /** Every pull the provider asks for. */
  /** Pulls of the provider's own not yet answered: a probe never starts beside one (I1). */
  const pulling = useRef(0);
  const pull = useCallback(() => {
    pulling.current += 1;
    return replica
      .refresh()
      .then(
        () => setBehind(false),
        (error: unknown) => {
          setBehind(true);
          throw error;
        },
      )
      .finally(() => {
        pulling.current -= 1;
      });
  }, [replica]);
  /** A probe: asks whether the server answers, unless a pull is already out asking. */
  const probe = useCallback(() => {
    if (pulling.current === 0) void pull().catch(() => {});
  }, [pull]);

  // The provider is there only while logged in, and so is the stream.
  useEffect(() => {
    let grace: number | undefined;
    const onLive = (open: boolean, ended = false) => {
      setLive(open);
      window.clearTimeout(grace);
      if (open) {
        haFeed.opened();
        return;
      }
      // Home Assistant as last heard is not live any more: the media bar goes off, its position stops. Not before a
      // second has passed without the stream open again: a return to the tab opens it anew at once, and the bar must
      // not blink off each time.
      grace = window.setTimeout(() => haFeed.reset(), HA_GRACE_MS);
      // The stream ending (or failing to open) is the first sign of a server gone: asked now, the banner is up within
      // a moment instead of at the next refresh (F18). Not while it is known gone (the probe asks), nor hidden.
      if (ended && replica.loaded() && !replica.offline() && document.visibilityState === 'visible') probe();
    };
    const close = followChanges(replica, pull, onLive, (message) => haFeed.take(message), takeLiveState);
    stream.current = close;
    return () => {
      window.clearTimeout(grace);
      stream.current = null;
      close();
      setLive(false);
      setLiveState(null);
      heldLive.current = null;
      haFeed.reset();
    };
  }, [replica, pull, probe, haFeed, takeLiveState]);

  useEffect(() => {
    // A failed one is left to the next; a lost session is the API client's to report.
    const refresh = () => void pull().catch(() => {});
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
  }, [replica, outbox, pull]);

  // While the server does not answer: asked every 2 s while the tab is visible (F18).
  useEffect(() => {
    if (!offline) return;
    const timer = window.setInterval(() => {
      if (document.visibilityState === 'visible') probe();
    }, OFFLINE_PROBE_MS);
    return () => window.clearInterval(timer);
  }, [offline, probe]);

  // Answered again: the stream opens at once rather than at its next try, which may be 30 s away.
  const wasOffline = useRef(false);
  useEffect(() => {
    if (wasOffline.current && !offline && !live) stream.current?.reopen();
    wasOffline.current = offline;
  }, [offline, live]);

  // Every minute. While a page asks for it and the stream is down or behind: every 15 s instead, only while the tab is
  // visible (its return refreshes).
  useEffect(() => {
    const refresh = () => void pull().catch(() => {});
    const timer = fast
      ? window.setInterval(() => {
          if (document.visibilityState === 'visible') refresh();
        }, QUICK_REFRESH_MS)
      : window.setInterval(refresh, REFRESH_MS);
    return () => window.clearInterval(timer);
  }, [pull, fast]);

  return (
    <ReplicaContext.Provider value={replica}>
      <OutboxContext.Provider value={outbox}>
        <QuickContext.Provider value={setQuick}>
          <LiveContext.Provider value={{ live: liveState, open: live }}>
            <HaFeedContext.Provider value={haFeed}>{children}</HaFeedContext.Provider>
          </LiveContext.Provider>
        </QuickContext.Provider>
      </OutboxContext.Provider>
    </ReplicaContext.Provider>
  );
}

export function useReplica(): Replica {
  const replica = useContext(ReplicaContext);
  if (replica === null) throw new Error('no ReplicaProvider above');
  return replica;
}

/** While the calling page is shown and the stream is down or behind, a visible tab refreshes every 15 s (WS16). */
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

/**
 * The shown live state (`shownLiveState`): the server's `live` state with this browser's own writes on top while the
 * stream is open, the page's own decision otherwise. Read at the server's time of the render.
 */
export function useShownLiveState(): ShownLive {
  const replica = useReplica();
  const outbox = useOutbox();
  const snapshot = useSnapshot();
  const { live, open } = useContext(LiveContext);
  const subscribeOutbox = useCallback((listener: () => void) => outbox.subscribe(listener), [outbox]);
  const confirmedChangeNo = useSyncExternalStore(subscribeOutbox, () => outbox.confirmedSeen());
  const subscribeReplica = useCallback((listener: () => void) => replica.subscribe(listener), [replica]);
  const cursor = useSyncExternalStore(subscribeReplica, () => replica.getCursor());
  const pending = outbox.pending();
  const dbId = replica.getDbId();
  // Worked out again when an input moves or the second turns (L7 and the 60 s guard read the time), not at every
  // render: typing in the form must not run the whole decision.
  const second = Math.floor(serverNow() / 1000);
  return useMemo(
    () =>
      shownLiveState({
        snapshot,
        live,
        open,
        dbId,
        cursor,
        confirmedChangeNo,
        pending,
        held: (id) => replica.heldRecord(id),
        nowMs: serverNow(),
      }),
    // eslint-disable-next-line react-hooks/exhaustive-deps -- `second` is the clock's part of the key
    [snapshot, live, open, dbId, cursor, confirmedChangeNo, pending, second],
  );
}

export function useOutboxState(): OutboxState {
  const outbox = useOutbox();
  const subscribe = useCallback((listener: () => void) => outbox.subscribe(listener), [outbox]);
  return useSyncExternalStore(subscribe, () => outbox.state());
}
