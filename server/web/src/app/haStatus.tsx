/**
 * Where the server's Home Assistant login stands (`GET /api/v1/ha`), shared by whoever shows it.
 *
 * `useHaStatus()` reads it when its user mounts and gives `reload` for after a login, a code or a logout. Under an
 * `HaStatusProvider` every user shares one status, and `HaStatusFeed` under it lays the changes channel's `ha_status`
 * messages (`useHaLiveStatus`) over it with `setStatus`: the app's frame mounts both, so Settings and the media bar go live
 * together. Without a provider (Settings alone, in its tests) the user keeps its own.
 */
import { createContext, useCallback, useContext, useEffect, useMemo, useRef, useState, type ReactNode } from 'react';

import type { HaStatus, HaStatusReply } from '../api/types';
import { useHaLiveStatus } from '../model/useHaLive';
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

  // What setStatus decides on: the reply shown now.
  const shown = useRef(state.reply);
  useEffect(() => {
    shown.current = state.reply;
  });

  const setStatus = useCallback(
    (status: HaStatus) => {
      const held = shown.current;
      // No reply to lay it over yet, or a login that came back (its URL and user unknown here): read it all.
      if (!held || (held.status === 'logged_out' && status !== 'logged_out')) {
        void reload();
        return;
      }
      const gone = status === 'logged_out' && !held.from_env;
      setState((now) =>
        now.reply ? { ...now, reply: { ...now.reply, status, ...(gone && { url: null, username: null }) } } : now,
      );
    },
    [reload],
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

/** Lays each `ha_status` of the changes channel over the provider's status. Renders nothing. */
export function HaStatusFeed(): null {
  // Not `useHaLive`: that one redraws each second while the player plays.
  const status = useHaLiveStatus();
  const setStatus = useSharedHaStatus()?.setStatus;
  useEffect(() => {
    if (status !== null) setStatus?.(status);
  }, [status, setStatus]);
  return null;
}
