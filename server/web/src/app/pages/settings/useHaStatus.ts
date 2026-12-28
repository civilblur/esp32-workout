/**
 * Where the server's Home Assistant login stands (`GET /api/v1/ha`): read when the section mounts and again after a
 * login, a code and a logout.
 *
 * The seam for live status (plan 6e Task 7, `useHaLive`): the changes channel's `ha_status` messages land here as
 * `setStatus` calls; the section reads its status from this hook alone.
 */
import { useCallback, useEffect, useRef, useState } from 'react';

import type { HaStatus, HaStatusReply } from '../../../api/types';
import { useHaApi } from '../../context';

export interface HaStatusState {
  /** `null` until the first answer. */
  reply: HaStatusReply | null;
  /** The last read failed; what was shown stays. */
  failed: boolean;
  reload: () => Promise<void>;
  /** A live status from elsewhere (the changes channel). */
  setStatus: (status: HaStatus) => void;
}

export function useHaStatus(): HaStatusState {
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
    (status: HaStatus) => setState((held) => (held.reply ? { ...held, reply: { ...held.reply, status } } : held)),
    [],
  );

  useEffect(() => {
    void reload();
  }, [reload]);

  return { ...state, reload, setStatus };
}
