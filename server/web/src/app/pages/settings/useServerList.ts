/** A list the server holds outside the records (devices, accounts). */
import { useCallback, useEffect, useRef, useState } from 'react';

import { useServerBack } from '../../ServerBanner';

export interface ServerList<T> {
  /** `null` until the first answer. */
  items: T[] | null;
  /** The last read failed. What was shown stays. */
  failed: boolean;
  /** Gives what this read got, or `null` when it failed. */
  reload: () => Promise<T[] | null>;
}

/** `read` must be the same function from render to render. */
export function useServerList<T>(read: () => Promise<T[]>): ServerList<T> {
  const [state, setState] = useState<{ items: T[] | null; failed: boolean }>({ items: null, failed: false });
  // Only the newest read lands, so an older answer never undoes a removal.
  const newest = useRef(0);

  const reload = useCallback(() => {
    const at = ++newest.current;
    return read().then(
      (items) => {
        if (at === newest.current) setState({ items, failed: false });
        return items;
      },
      () => {
        if (at === newest.current) setState((held) => ({ ...held, failed: true }));
        return null;
      },
    );
  }, [read]);

  useEffect(() => {
    void reload();
  }, [reload]);
  // The server back: read again.
  useServerBack(() => void reload());

  return { ...state, reload };
}
