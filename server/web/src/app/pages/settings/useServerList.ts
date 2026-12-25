/** A list the server holds outside the records (devices, accounts). */
import { useCallback, useEffect, useRef, useState } from 'react';

export interface ServerList<T> {
  /** `null` until the first answer. */
  items: T[] | null;
  /** The last read failed. What was shown stays. */
  failed: boolean;
  reload: () => Promise<void>;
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
      },
      () => {
        if (at === newest.current) setState((held) => ({ ...held, failed: true }));
      },
    );
  }, [read]);

  useEffect(() => {
    void reload();
  }, [reload]);

  return { ...state, reload };
}
