/**
 * Where the server's Home Assistant login stands (`GET /api/v1/ha`), shared by whoever shows it.
 *
 * `useHaStatus()` reads it when its user mounts and gives `reload` for after a login, a code or a logout. Under an
 * `HaStatusProvider` every user shares one status; that is the seam for live status (plan 6e Task 7): `useHaLive`,
 * under the same provider, feeds the changes channel's `ha_status` messages in with `setStatus`. Without a provider
 * (Settings alone, as now) the user keeps its own.
 */
import { createContext, useCallback, useContext, useEffect, useMemo, useRef, useState, type ReactNode } from 'react';

import type { HaStatus, HaStatusReply } from '../api/types';
import { useHaApi } from './context';

export interface HaStatusState {
  /** `null` until the first answer. */
  reply: HaStatusReply | null;
  /** The last read failed; what was shown stays. */
  failed: boolean;
  reload: () => Promise<void>;
  /** A live status from elsewhere (the changes channel). Logged out, a login typed in the web app has no URL or user. */
  setStatus: (status: HaStatus) => void;
}

function useHaStatusState(): HaStatusState {
  const ha = useHaApi();
  const [state, setState] = useState<{ reply: HaStatusReply | null; failed: boolean }>({ reply: null, failed: false });
  // Only the newest read lands.
  const newest = useRef(0);

  const reload = useCallback(() => {
    const at = ++newest.current;
    return ha.status().then(
      (reply) => {
        if (at === newest.current) setState({ reply, failed: false });
      },
      () => {
        if (at === newest.current) setState((held) => ({ ...held, failed: true }));
      },
    );
  }, [ha]);

  const setStatus = useCallback(
    (status: HaStatus) =>
      setState((held) => {
        if (!held.reply) return held;
        const gone = status === 'logged_out' && !held.reply.from_env;
        return { ...held, reply: { ...held.reply, status, ...(gone && { url: null, username: null }) } };
      }),
    [],
  );

  return useMemo(() => ({ ...state, reload, setStatus }), [state, reload, setStatus]);
}

const Context = createContext<HaStatusState | null>(null);

export function HaStatusProvider({ children }: { children: ReactNode }) {
  const state = useHaStatusState();
  return <Context value={state}>{children}</Context>;
}

export function useHaStatus(): HaStatusState {
  const shared = useContext(Context);
  const own = useHaStatusState();
  const state = shared ?? own;
  const { reload } = state;
  useEffect(() => {
    void reload();
  }, [reload]);
  return state;
}

/** The provider's status, for what feeds it (`useHaLive`); `null` without a provider. */
export const useSharedHaStatus = (): HaStatusState | null => useContext(Context);
