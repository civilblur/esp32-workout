/** Home Assistant's picker lists through the server's login (`GET /api/v1/ha/options`), read while it is connected. */
import { useCallback, useEffect, useRef, useState } from 'react';

import { codeOf } from './failureText';
import type { HaOption, HaOptionKind } from '../../../api/types';
import { useHaApi } from '../../context';

export const HA_KINDS: readonly HaOptionKind[] = ['notify', 'media_player', 'light', 'presence', 'tts', 'action'];

export type HaList =
  | { phase: 'loading' }
  | { phase: 'loaded'; options: HaOption[]; fetchedAtMs: number }
  | { phase: 'failed'; code: string };

export interface HaLists {
  lists: Record<HaOptionKind, HaList>;
  /** When the newest of the lists was fetched from Home Assistant; `null` before any. */
  fetchedAtMs: number | null;
  /** One list again, fetched anew by the server (TRY AGAIN). */
  reload: (kind: HaOptionKind) => void;
  /** Every list fetched anew (UPDATE LISTS). */
  updateAll: () => void;
  /** UPDATE LISTS is on its way. */
  updating: boolean;
}

const loading = Object.fromEntries(HA_KINDS.map((kind) => [kind, { phase: 'loading' }])) as Record<
  HaOptionKind,
  HaList
>;

/** `connected`: the server can read Home Assistant now; the lists are read when it becomes so. */
export function useHaLists(connected: boolean): HaLists {
  const ha = useHaApi();
  const [lists, setLists] = useState(loading);
  const [updating, setUpdating] = useState(false);
  // Per kind, only the newest read lands.
  const newest = useRef<Partial<Record<HaOptionKind, number>>>({});

  const read = useCallback(
    (kind: HaOptionKind, refresh: boolean) => {
      const at = (newest.current[kind] ?? 0) + 1;
      newest.current[kind] = at;
      const land = (list: HaList) => {
        if (newest.current[kind] === at) setLists((held) => ({ ...held, [kind]: list }));
      };
      setLists((held) => (held[kind].phase === 'loaded' && refresh ? held : { ...held, [kind]: { phase: 'loading' } }));
      return ha.options(kind, refresh).then(
        (reply) => land({ phase: 'loaded', options: reply.options, fetchedAtMs: reply.fetched_at_ms }),
        (error: unknown) => land({ phase: 'failed', code: codeOf(error) }),
      );
    },
    [ha],
  );

  useEffect(() => {
    if (connected) HA_KINDS.forEach((kind) => void read(kind, false));
  }, [connected, read]);

  const updateAll = useCallback(() => {
    setUpdating(true);
    void Promise.all(HA_KINDS.map((kind) => read(kind, true))).finally(() => setUpdating(false));
  }, [read]);

  const reload = useCallback((kind: HaOptionKind) => void read(kind, true), [read]);

  const times = HA_KINDS.flatMap((kind) => {
    const list = lists[kind];
    return list.phase === 'loaded' ? [list.fetchedAtMs] : [];
  });
  const fetchedAtMs = times.length > 0 ? Math.max(...times) : null;

  return { lists, fetchedAtMs, reload, updateAll, updating };
}
